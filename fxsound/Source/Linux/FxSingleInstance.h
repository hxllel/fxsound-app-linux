/*
FxSound
Copyright (C) 2025  FxSound LLC

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once

#include <JuceHeader.h>

#if !JUCE_WINDOWS

#include <functional>

// Single instance + command line forwarding for Linux.
//
// On Windows JUCE sends the command line of a second launch to the running instance
// (JUCEApplication::anotherInstanceStarted). On Linux that part of JUCE is not implemented
// (MessageManager::broadcastMessage is a TODO), so "FxSound --power 0" with the app open did
// nothing. This replaces it with a Unix socket in $XDG_RUNTIME_DIR (private to the user):
//
//   second launch: connect, send the command line, print the reply (used by --status), exit
//   first launch:  listen; each command line is applied on the message thread, then answered
class FxSingleInstance : private juce::Thread
{
public:
	// Runs on the message thread; the returned text is sent back to the second launch.
	using Handler = std::function<juce::String(const juce::String& command_line)>;

	FxSingleInstance();
	~FxSingleInstance() override;

	// Returns true if another instance is running: it has received command_line and replied
	// (the reply is written to stdout). The caller should then quit.
	static bool forwardToRunningInstance(const juce::String& command_line);

	// Starts accepting command lines from later launches.
	bool start(Handler handler);

private:
	void run() override;
	void serve(int client_fd);
	static juce::String getSocketPath();

	Handler handler_;
	int listen_fd_ = -1;

	JUCE_DECLARE_NON_COPYABLE(FxSingleInstance)
};

#endif
