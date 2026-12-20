/*
FxSound
Copyright (C) 2025  FxSound LLC

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Affero General Public License for more details.

You should have received a copy of the GNU Affero General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <JuceHeader.h>
#if JUCE_WINDOWS
#include <comdef.h>
#endif
#include "GUI/FxSystemTrayView.h"
#include "GUI/FxController.h"
#include "GUI/FxTheme.h"
#include "GUI/FxMainWindow.h"
#include "AudioPassthru.h"

#if JUCE_WINDOWS
#include <dbghelp.h>

#pragma comment(lib, "dbghelp.lib")

// Do not use high-performance GPU on laptops with dual graphics adapters
extern "C" {
    __declspec(dllexport) DWORD NvOptimusEnablement = 0x00000000;

    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 0;
}
#else
#include "Linux/FxSingleInstance.h"
#include <csignal>
#include <execinfo.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

//==============================================================================
class FxSoundApplication : public JUCEApplication
{
public:
    //==============================================================================
    FxSoundApplication() { }

    const String getApplicationName() override       { return ProjectInfo::projectName; }
    const String getApplicationVersion() override    { return ProjectInfo::versionString; }
#if JUCE_WINDOWS
    bool moreThanOneInstanceAllowed() override       { return false; }
#else
    // JUCE cannot forward the command line to the running instance on Linux; FxSingleInstance does.
    bool moreThanOneInstanceAllowed() override       { return true; }
#endif

    //==============================================================================
    void initialise (const String& commandline) override
    {
        // This method is where you should put your application's initialisation code..
        try
        {
#if JUCE_WINDOWS
            SetUnhandledExceptionFilter(unhandledExceptionFilter);
            start_tick_ = GetTickCount64();

            HRESULT hRes = CoInitializeEx(0, COINIT_MULTITHREADED);
            if (SUCCEEDED(hRes))
            {
                CoInitializeSecurity(NULL, -1, NULL, NULL, RPC_C_AUTHN_LEVEL_DEFAULT,
                    RPC_C_IMP_LEVEL_IMPERSONATE, NULL, EOAC_NONE, NULL);
            }
#else
            // Another FxSound is running: it applies this command line (and answers --status).
            if (FxSingleInstance::forwardToRunningInstance(commandline))
            {
                quit();
                return;
            }

            installCrashHandler();
#endif
            
            LookAndFeel::setDefaultLookAndFeel(&theme_);

            setWorkingDirectory();

            FxController::getInstance().initConfig(commandline);

            audio_passthru_ = std::make_unique<AudioPassthru>();
            main_window_ = std::make_unique<FxMainWindow>();
            system_tray_view_.reset(new FxSystemTrayView());

            FxController::getInstance().init(main_window_.get(), system_tray_view_.get(), audio_passthru_.get());

#if !JUCE_WINDOWS
            single_instance_ = std::make_unique<FxSingleInstance>();
            single_instance_->start([this](const String& command_line) -> String
            {
                // Launching FxSound again with no options brings the window up (useful when the
                // desktop shows no tray icon).
                if (command_line.trim().isEmpty())
                {
                    FxController::getInstance().showMainWindow();
                    return {};
                }

                anotherInstanceStarted(command_line);

                if (command_line.contains("--status"))
                    return FxController::getStatusFile().loadFileAsString();
                return {};
            });
#endif
        }
        catch (const std::exception& e)
        {
            auto& controller = FxController::getInstance();
            controller.logMessage(String::formatted("std::exception: %s\n", e.what()));

            CaptureAndLogCallStack();

            quit();
        }
        catch (...)
        {
            auto& controller = FxController::getInstance();
            controller.logMessage("Unknown exception\n");

            CaptureAndLogCallStack();

            quit();
        }
    }

    void shutdown() override
    {
#if !JUCE_WINDOWS
        single_instance_.reset(); // stop taking commands before tearing the app down
#endif

        if (main_window_.get() != nullptr)
        {
            FxController::getInstance().autoSaveModifiedPreset();
            FxController::getInstance().stopTimer();

            audio_passthru_.reset();

#if JUCE_WINDOWS
            // UIA holds COM references to AccessibilityNativeHandle objects for
            // desktop-resident components. Release those references before the
            // components are destroyed, so their COM refcounts reach zero in the
            // destructor chain rather than after static destructors have already run.
            disconnectUiaProviders("before window teardown");
#endif

            system_tray_view_.reset();

            main_window_.reset(); // (deletes our window)

#if JUCE_WINDOWS

            // Destroying a window makes Windows send it a final WM_GETOBJECT, and
            // JUCE answers that by creating an accessibility handler on demand. A
            // provider handed out that way is created after the call above, so
            // nothing releases it and the leak detector reports one surviving
            // AccessibilityNativeHandle. Disconnect once more now that every window
            // is gone - still before CoUninitialize(), or the disconnect cannot run.
            disconnectUiaProviders("after window teardown");
#endif

            logRemainingDesktopComponents();
        }

        LocalisedStrings::setCurrentMappings(nullptr);
        LookAndFeel::setDefaultLookAndFeel(nullptr);

#if JUCE_WINDOWS
        CoUninitialize();
#endif
    }

    //==============================================================================
    void systemRequestedQuit() override
    {
        // This is called when the app is being asked to quit: you can ignore this
        // request and let the app carry on running, or call quit() to allow the app to close.
        
        quit();
    }

    void anotherInstanceStarted (const String& commandline) override
    {
        FxController::getInstance().applyConfig(commandline);
    }

private:
    FxTheme theme_;
    static constexpr int MAX_FRAMES = 64;
#if !JUCE_WINDOWS
    static constexpr uint32_t MIN_UPTIME_FOR_RELAUNCH_MS = 60 * 1000;
    static inline uint32_t start_tick_ = 0;
    static inline int crash_log_fd_ = -1;
    static inline char exe_path_[4096] = {};

    // Crash handling: what the Windows build does with SetUnhandledExceptionFilter and a minidump.
    // The handler only calls async-signal-safe functions (write, backtrace_symbols_fd, fork, exec),
    // so everything it needs is prepared here: the log file is opened and the path copied.
    static void installCrashHandler()
    {
        start_tick_ = Time::getMillisecondCounter();

        auto log_dir = File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile("FxSound");
        log_dir.createDirectory();
        crash_log_fd_ = ::open(log_dir.getChildFile("fxsound_crash.log").getFullPathName().toRawUTF8(),
                               O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);

        File::getSpecialLocation(File::currentExecutableFile).getFullPathName()
            .copyToUTF8(exe_path_, sizeof(exe_path_));

        void* warm_up[1];
        backtrace(warm_up, 1); // loads libgcc now: it may allocate, which is not allowed in the handler

        struct sigaction action = {};
        action.sa_handler = crashSignalHandler;
        action.sa_flags = (int)SA_RESETHAND; // a second fault in the handler ends the process
        sigemptyset(&action.sa_mask);
        for (int sig : { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT })
            sigaction(sig, &action, nullptr);
    }

    static void writeCrashLog(const char* text)
    {
        if (crash_log_fd_ >= 0)
        {
            auto ignored = ::write(crash_log_fd_, text, std::strlen(text));
            juce::ignoreUnused(ignored);
        }
    }

    static void crashSignalHandler(int sig)
    {
        writeCrashLog("\nFxSound crashed, signal ");
        writeCrashLog(sig == SIGSEGV ? "SIGSEGV" : sig == SIGBUS ? "SIGBUS" : sig == SIGILL ? "SIGILL"
                    : sig == SIGFPE ? "SIGFPE" : sig == SIGABRT ? "SIGABRT" : "?");
        writeCrashLog("\n");

        void* frames[MAX_FRAMES];
        int count = backtrace(frames, MAX_FRAMES);
        if (crash_log_fd_ >= 0)
            backtrace_symbols_fd(frames, count, crash_log_fd_);

        // Start a fresh instance so the app does not just disappear from the tray, unless the
        // crash came right after start (crash loop).
        if (Time::getMillisecondCounter() - start_tick_ >= MIN_UPTIME_FOR_RELAUNCH_MS && exe_path_[0] != 0)
        {
            writeCrashLog("Relaunching after crash\n");
            pid_t pid = fork();
            if (pid == 0)
            {
                setsid();
                if (fork() == 0)
                    execl("/bin/sh", "sh", "-c", "sleep 3; exec \"$0\"", exe_path_, (char*)nullptr);
                _exit(0);
            }
            if (pid > 0)
                waitpid(pid, nullptr, 0);
        }
        else
        {
            writeCrashLog("Crashed shortly after start, not relaunching\n");
        }

        // SA_RESETHAND restored the default action: re-raise so the process ends with the signal.
        raise(sig);
    }

    static void CaptureAndLogCallStack()
    {
        void* frames[MAX_FRAMES];
        int count = backtrace(frames, MAX_FRAMES);
        char** symbols = backtrace_symbols(frames, count);

        String stacktrace_info;
        for (int i = 0; i < count; i++)
            stacktrace_info << (symbols != nullptr ? String(symbols[i]) : String::toHexString((pointer_sized_int)frames[i])) << "\n";
        std::free(symbols);

        FxController::getInstance().logMessage(stacktrace_info);
    }
#else
    static constexpr ULONGLONG MIN_UPTIME_FOR_RELAUNCH_MS = 60 * 1000;
    static inline ULONGLONG start_tick_ = 0;

    static LONG WINAPI unhandledExceptionFilter(EXCEPTION_POINTERS* exception_info)
    {
        auto& controller = FxController::getInstance();
     
        auto logPath = File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile("FxSound");
        if (!logPath.exists()) {
            logPath.createDirectory();
        }

        juce::File dumpFile = logPath.getChildFile("fxsound.dmp");
        HANDLE hFile = CreateFileW(dumpFile.getFullPathName().toWideCharPointer(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL, nullptr);

        if (hFile != INVALID_HANDLE_VALUE)
        {
            MINIDUMP_EXCEPTION_INFORMATION dumpInfo;
            dumpInfo.ThreadId = GetCurrentThreadId();
            dumpInfo.ExceptionPointers = exception_info;
            dumpInfo.ClientPointers = FALSE;

            MiniDumpWriteDump(GetCurrentProcess(),
                GetCurrentProcessId(),
                hFile,
                MiniDumpNormal,
                &dumpInfo,
                nullptr,
                nullptr);

            CloseHandle(hFile);
        }

        String message = String::formatted(
            "Unhandled exception\nException code: 0x%X\nException flags: 0x%X\nException address: 0x%p\n",
            exception_info->ExceptionRecord->ExceptionCode,
            exception_info->ExceptionRecord->ExceptionFlags,
            exception_info->ExceptionRecord->ExceptionAddress
        );

        controller.logMessage("\n" + message);

        // Capture stack based on crash context
        CaptureAndLogCallStack(exception_info->ContextRecord);

        relaunchAfterCrash();

        return EXCEPTION_EXECUTE_HANDLER;
    }

    // Starts a fresh instance after a crash so the app doesn't just disappear from the tray.
    // Skipped when the process crashed shortly after starting, to avoid a crash loop.
    static void relaunchAfterCrash()
    {
        auto& controller = FxController::getInstance();

        if (GetTickCount64() - start_tick_ < MIN_UPTIME_FOR_RELAUNCH_MS)
        {
            controller.logMessage("Crashed shortly after start, not relaunching\n");
            return;
        }

        controller.logMessage("Relaunching after crash\n");
        FxController::launchNewInstance();
    }

    static void CaptureAndLogCallStack(CONTEXT* context = nullptr)
    {
        auto& controller = FxController::getInstance();
        String stacktrace_info;

        HANDLE process = GetCurrentProcess();
        HANDLE thread = GetCurrentThread();

        SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
        SymInitialize(process, NULL, TRUE);

        if (context == nullptr)
        {
            // No crash context - capture live callstack
            void* frames[MAX_FRAMES];
            USHORT capturedFrames = CaptureStackBackTrace(0, MAX_FRAMES, frames, NULL);

            char buffer[sizeof(SYMBOL_INFO) + 256] = { 0 };
            SYMBOL_INFO* symbol = (SYMBOL_INFO*)buffer;
            symbol->MaxNameLen = 255;
            symbol->SizeOfStruct = sizeof(SYMBOL_INFO);

            for (USHORT i = 0; i < capturedFrames; i++)
            {
                if (SymFromAddr(process, (DWORD64)frames[i], 0, symbol))
                {
                    stacktrace_info += String::formatted("%S at 0x%llX\n", symbol->Name, symbol->Address);

                    DWORD displacement;
                    IMAGEHLP_LINE64 line = { sizeof(IMAGEHLP_LINE64) };
                    if (SymGetLineFromAddr64(process, (DWORD64)frames[i], &displacement, &line))
                    {
                        char* file_name = std::strrchr(line.FileName, '\\');
                        file_name = file_name ? (file_name + 1) : line.FileName;
                        stacktrace_info += String::formatted("    File: %S, Line: %d\n", file_name, line.LineNumber);
                    }
                }
                else
                {
                    stacktrace_info += String::formatted("Unknown function at 0x%p\n", frames[i]);
                }
            }
        }
        else
        {
            // Crash context - walk using StackWalk64
            STACKFRAME64 stackFrame = { 0 };
#if defined(_M_IX86)
            DWORD machineType = IMAGE_FILE_MACHINE_I386;
            stackFrame.AddrPC.Offset = context->Eip;
            stackFrame.AddrPC.Mode = AddrModeFlat;
            stackFrame.AddrFrame.Offset = context->Ebp;
            stackFrame.AddrFrame.Mode = AddrModeFlat;
            stackFrame.AddrStack.Offset = context->Esp;
            stackFrame.AddrStack.Mode = AddrModeFlat;
#elif defined(_M_X64)
            DWORD machineType = IMAGE_FILE_MACHINE_AMD64;
            stackFrame.AddrPC.Offset = context->Rip;
            stackFrame.AddrPC.Mode = AddrModeFlat;
            stackFrame.AddrFrame.Offset = context->Rsp;
            stackFrame.AddrFrame.Mode = AddrModeFlat;
            stackFrame.AddrStack.Offset = context->Rsp;
            stackFrame.AddrStack.Mode = AddrModeFlat;
#elif defined(_M_ARM64)
            DWORD machineType = IMAGE_FILE_MACHINE_ARM64;
            stackFrame.AddrPC.Offset = context->Pc;
            stackFrame.AddrPC.Mode = AddrModeFlat;
            stackFrame.AddrFrame.Offset = context->Fp;
            stackFrame.AddrFrame.Mode = AddrModeFlat;
            stackFrame.AddrStack.Offset = context->Sp;
            stackFrame.AddrStack.Mode = AddrModeFlat;
#else
#error Unsupported platform
#endif

            char buffer[sizeof(SYMBOL_INFO) + 256] = { 0 };
            SYMBOL_INFO* symbol = (SYMBOL_INFO*)buffer;
            symbol->MaxNameLen = 255;
            symbol->SizeOfStruct = sizeof(SYMBOL_INFO);

            for (int frame = 0; frame < MAX_FRAMES; ++frame)
            {
                if (!StackWalk64(machineType, process, thread, &stackFrame, context, NULL,
                    SymFunctionTableAccess64, SymGetModuleBase64, NULL))
                {
                    break;
                }

                if (stackFrame.AddrPC.Offset == 0)
                    break;

                DWORD64 address = stackFrame.AddrPC.Offset;

                if (SymFromAddr(process, address, 0, symbol))
                {
                    stacktrace_info += String::formatted("%S at 0x%llX\n", symbol->Name, symbol->Address);

                    DWORD displacement;
                    IMAGEHLP_LINE64 line = { sizeof(IMAGEHLP_LINE64) };
                    if (SymGetLineFromAddr64(process, address, &displacement, &line))
                    {
                        char* file_name = std::strrchr(line.FileName, '\\');
                        file_name = file_name ? (file_name + 1) : line.FileName;
                        stacktrace_info += String::formatted("    File: %S, Line: %d\n", file_name, line.LineNumber);
                    }
                }
                else
                {
                    stacktrace_info += String::formatted("Unknown function at 0x%llX\n", address);
                }
            }
        }

        SymCleanup(process);

        controller.logMessage(stacktrace_info);
    }

    // Releases the COM references UIA holds on JUCE's accessibility providers.
    // Resolved dynamically so this adds no link-time dependency on UIAutomationCore.
    static void disconnectUiaProviders(const String& when)
    {
        auto& controller = FxController::getInstance();

        HMODULE h_uia = GetModuleHandleW(L"UIAutomationCore.dll");
        if (h_uia == nullptr)
        {
            controller.logMessage("UiaDisconnectAllProviders (" + when + "): UIAutomationCore.dll not loaded");
            return;
        }

        typedef HRESULT (WINAPI* UiaDisconnectAllProvidersFunc)();
        auto disconnect_all_providers = (UiaDisconnectAllProvidersFunc)GetProcAddress(h_uia, "UiaDisconnectAllProviders");
        if (disconnect_all_providers == nullptr)
        {
            controller.logMessage("UiaDisconnectAllProviders (" + when + "): entry point not found");
            return;
        }

        auto result = disconnect_all_providers();
        controller.logMessage("UiaDisconnectAllProviders (" + when + "): 0x" + String::toHexString((int)result));
    }

#endif

    // Logs nothing when the teardown is clean. Anything listed here outlives
    // shutdown() and is destroyed only in DeletedAtShutdown::deleteAll(), by which
    // point COM is uninitialised and its accessibility provider cannot be released.
    static void logRemainingDesktopComponents()
    {
        auto& desktop = Desktop::getInstance();

        for (int i = 0; i < desktop.getNumComponents(); i++)
        {
            if (auto* component = desktop.getComponent(i))
            {
                auto name = component->getName();
                FxController::getInstance().logMessage("Component still on desktop at shutdown: "
                                                       + (name.isEmpty() ? String("<unnamed>") : name));
            }
        }
    }

    void setWorkingDirectory()
    {
#if !JUCE_WINDOWS
        // Factory presets (Factsoft/) are looked up relative to the executable's folder.
        File::getSpecialLocation(File::currentExecutableFile).getParentDirectory().setAsCurrentWorkingDirectory();
#else
        wchar_t module_file[MAX_PATH];
        DWORD length = GetModuleFileName(NULL, module_file, MAX_PATH);
        if (length > 0)
        {
            std::wstring path(module_file);
            size_t pos = path.find_last_of(L"\\/");
            if (pos != std::string::npos)
            {
                SetCurrentDirectory(path.substr(0, pos).c_str());
            }
        }
#endif
    };

    std::unique_ptr<FxMainWindow> main_window_;
    
    std::unique_ptr<FxSystemTrayView> system_tray_view_;
    std::unique_ptr<AudioPassthru> audio_passthru_;
#if !JUCE_WINDOWS
    std::unique_ptr<FxSingleInstance> single_instance_;
#endif
};

//==============================================================================
// This macro generates the main() routine that launches the app.
START_JUCE_APPLICATION (FxSoundApplication)
