/*
FxSound
Copyright (C) 2025  FxSound LLC

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "FxSingleInstance.h"

#if !JUCE_WINDOWS

#include <cerrno>
#include <cstdio>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace
{
	constexpr int kMaxMessageBytes = 64 * 1024;
	constexpr int kClientTimeoutMs = 15000;	// second launch waits this long for the reply
	constexpr int kApplyTimeoutMs = 10000;	// server waits this long for the message thread

	bool makeAddress(const juce::String& path, sockaddr_un& address)
	{
		address = {};
		address.sun_family = AF_UNIX;
		auto utf8 = path.toRawUTF8();
		if (std::strlen(utf8) >= sizeof(address.sun_path))
			return false;
		std::strcpy(address.sun_path, utf8);
		return true;
	}

	bool writeAll(int fd, const char* data, size_t size)
	{
		while (size > 0)
		{
			auto written = ::send(fd, data, size, MSG_NOSIGNAL);
			if (written < 0)
			{
				if (errno == EINTR)
					continue;
				return false;
			}
			data += written;
			size -= (size_t)written;
		}
		return true;
	}

	// Reads until the peer closes its side, or limit/timeout.
	juce::String readAll(int fd, int timeout_ms)
	{
		juce::MemoryBlock data;
		char buffer[4096];
		auto deadline = juce::Time::getMillisecondCounter() + (juce::uint32)timeout_ms;
		while ((int)data.getSize() < kMaxMessageBytes)
		{
			auto now = juce::Time::getMillisecondCounter();
			if (now >= deadline)
				break;
			pollfd p = { fd, POLLIN, 0 };
			int ready = ::poll(&p, 1, (int)(deadline - now));
			if (ready < 0 && errno == EINTR)
				continue;
			if (ready <= 0)
				break;
			auto count = ::recv(fd, buffer, sizeof(buffer), 0);
			if (count < 0 && errno == EINTR)
				continue;
			if (count <= 0)
				break;
			data.append(buffer, (size_t)count);
		}
		return juce::String::fromUTF8((const char*)data.getData(), (int)data.getSize());
	}
}

FxSingleInstance::FxSingleInstance() : juce::Thread("FxSound instance server")
{
}

FxSingleInstance::~FxSingleInstance()
{
	signalThreadShouldExit();
	stopThread(3000);
	if (listen_fd_ >= 0)
	{
		::close(listen_fd_);
		::unlink(getSocketPath().toRawUTF8());
	}
}

juce::String FxSingleInstance::getSocketPath()
{
	auto runtime_dir = juce::SystemStats::getEnvironmentVariable("XDG_RUNTIME_DIR", {});
	if (runtime_dir.isNotEmpty() && juce::File(runtime_dir).isDirectory())
		return juce::File(runtime_dir).getChildFile("fxsound.sock").getFullPathName();

	return "/tmp/fxsound-" + juce::String((int)::getuid()) + ".sock";
}

bool FxSingleInstance::forwardToRunningInstance(const juce::String& command_line)
{
	sockaddr_un address;
	if (!makeAddress(getSocketPath(), address))
		return false;

	int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (fd < 0)
		return false;

	if (::connect(fd, (sockaddr*)&address, sizeof(address)) != 0)
	{
		::close(fd);
		return false; // nobody listening (or a stale socket from a crash): we are the first
	}

	auto utf8 = command_line.toStdString();
	bool sent = writeAll(fd, utf8.data(), utf8.size());
	::shutdown(fd, SHUT_WR);

	if (sent)
	{
		auto reply = readAll(fd, kClientTimeoutMs);
		if (reply.isNotEmpty())
		{
			std::fputs(reply.toRawUTF8(), stdout);
			if (!reply.endsWithChar('\n'))
				std::fputc('\n', stdout);
			std::fflush(stdout);
		}
	}

	::close(fd);
	return true;
}

bool FxSingleInstance::start(Handler handler)
{
	handler_ = std::move(handler);

	auto path = getSocketPath();
	sockaddr_un address;
	if (!makeAddress(path, address))
		return false;

	listen_fd_ = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (listen_fd_ < 0)
		return false;

	// A socket file left by a crashed instance: forwardToRunningInstance() already found
	// nobody listening on it, so it can go.
	::unlink(path.toRawUTF8());

	auto old_mask = ::umask(0077); // only this user may connect
	int bound = ::bind(listen_fd_, (sockaddr*)&address, sizeof(address));
	::umask(old_mask);

	if (bound != 0 || ::listen(listen_fd_, 4) != 0)
	{
		::close(listen_fd_);
		listen_fd_ = -1;
		return false;
	}

	return startThread();
}

void FxSingleInstance::run()
{
	while (!threadShouldExit())
	{
		pollfd p = { listen_fd_, POLLIN, 0 };
		if (::poll(&p, 1, 200) <= 0)
			continue;

		int client = ::accept4(listen_fd_, nullptr, nullptr, SOCK_CLOEXEC);
		if (client >= 0)
		{
			serve(client);
			::close(client);
		}
	}
}

void FxSingleInstance::serve(int client_fd)
{
	auto command_line = readAll(client_fd, 2000);

	// The handler touches the GUI and FxController, so it runs on the message thread.
	struct Pending
	{
		juce::WaitableEvent done;
		juce::String reply;
	};
	auto pending = std::make_shared<Pending>();
	auto handler = handler_;

	juce::MessageManager::callAsync([pending, handler, command_line]()
	{
		if (handler)
			pending->reply = handler(command_line);
		pending->done.signal();
	});

	// Wait in short steps so shutting down never blocks on a message thread that is itself
	// waiting for this thread to stop.
	for (int waited = 0; waited < kApplyTimeoutMs && !threadShouldExit(); waited += 100)
	{
		if (pending->done.wait(100))
		{
			auto utf8 = pending->reply.toStdString();
			writeAll(client_fd, utf8.data(), utf8.size());
			return;
		}
	}
}

#endif
