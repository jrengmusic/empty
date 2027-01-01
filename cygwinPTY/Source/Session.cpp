#include "Session.h"

Session::Session (const Runtime& sessionRuntime, HANDLE sizeHandle, int64_t packedWinsize, int newBufferSize, jam::Strings shellArguments)
    : bufferSize { newBufferSize },
      runtime { sessionRuntime },
      sizePipe { sizeHandle, &CloseHandle },
      arguments (std::move (shellArguments)),
      startSize { getWinsize (packedWinsize) }
{
    [[maybe_unused]] const auto isCreated { runtime.pthreadCreate (&masterReader, nullptr, [] (void* session) -> void*
    {
        static_cast<Session*> (session)->run();
        return nullptr;
    }, this) == 0 };
    EXPECT (isCreated);
}

Session::~Session()
{
    static constexpr int killSignal { 9 };

    if (masterReader != nullptr)
        runtime.pthreadJoin (masterReader, nullptr);

    if (const auto pid { shell.load (std::memory_order_acquire) }; pid > 0)
        runtime.kill (pid, killSignal);

    if (master >= 0)
        runtime.close (master);
}

void Session::handleAsyncUpdate()
{
    stdio.applyPendingData ([this] (const char* data, int size)
    {
        const auto numWritten { runtime.write (master, data, static_cast<size_t> (size)) };
        const auto error { numWritten < 0 ? *runtime.errorNumber() : 0 };
        const auto isBlocked { error == wouldBlock or error == interruptedCall };
        const auto isPartial { numWritten >= 0 and numWritten < size };

        if (isBlocked or isPartial)
            triggerAsyncUpdate();

        return static_cast<int> (jam::Utilities::findMaximum (int64_t { 0 }, numWritten));
    });

    setWinsize();
}

void Session::configureSpawnedShell (int slave, int spawned)
{
    static constexpr std::array<int, 3> ignoredTerminalSignals { hangupSignal, backgroundReadSignal, backgroundWriteSignal };
    static constexpr uintptr_t ignoreAction { 1 };

    shell.store (spawned, std::memory_order_release);

    for (const auto ignoredSignal : ignoredTerminalSignals)
        runtime.signal (ignoredSignal, reinterpret_cast<void (*) (int)> (ignoreAction));

    runtime.setpgid (spawned, spawned);
    runtime.tcsetpgrp (slave, spawned);
    shellProcessId = static_cast<DWORD> (runtime.cygwinInternal (getWindowsProcessId, spawned));

    if (shellProcessId != 0)
        shellProcess.reset (OpenProcess (SYNCHRONIZE, FALSE, shellProcessId));
}

bool Session::openShell()
{
    static constexpr int setControllingTerminal { 0x540e };

    int slave { -1 };
    int spawned { -1 };
    const auto ptyResult { runtime.openpty (&master, &slave, nullptr, nullptr, &startSize) };

    if (ptyResult == 0)
    {
        runtime.fcntl (master, setDescriptorFlags, closeOnExec);
        runtime.fcntl (slave, setDescriptorFlags, closeOnExec);

        if (runtime.ioctl (slave, setControllingTerminal, 0) == 0)
        {
            spawned = spawnShell (slave);

            if (spawned > 0)
                configureSpawnedShell (slave, spawned);
        }

        runtime.close (slave);
    }

    return spawned > 0;
}

int Session::spawnShell (int slave) const
{
    static constexpr int noWait { 2 };
    static constexpr std::array<DWORD, 3> standardHandleIds { STD_INPUT_HANDLE, STD_OUTPUT_HANDLE, STD_ERROR_HANDLE };

    jam::Array<jam::String> ownedArguments;
    ownedArguments.ensureStorageAllocated (arguments.size());

    for (int index { 0 }; index < arguments.size(); ++index)
        ownedArguments.add (arguments.at (index));

    jam::Array<const char*> shellArguments;
    shellArguments.ensureStorageAllocated (ownedArguments.size() + 1);

    for (const auto& argument : ownedArguments)
        shellArguments.add (argument.c_str());

    shellArguments.add (nullptr);

    std::array<HANDLE, standardHandleIds.size()> standardHandles {};
    std::array<int, standardHandleIds.size()> savedFds {};

    for (int fd { 0 }; fd < static_cast<int> (standardHandles.size()); ++fd)
        standardHandles.at (fd) = GetStdHandle (standardHandleIds.at (fd));

    for (int fd { 0 }; fd < static_cast<int> (savedFds.size()); ++fd)
    {
        savedFds.at (fd) = runtime.dup (fd);

        if (savedFds.at (fd) >= 0)
            runtime.fcntl (savedFds.at (fd), setDescriptorFlags, closeOnExec);

        runtime.dup2 (slave, fd);
    }

    const auto pid { runtime.spawnv (noWait, shellArguments.at (0), shellArguments.data()) };

    for (int fd { 0 }; fd < static_cast<int> (savedFds.size()); ++fd)
    {
        if (savedFds.at (fd) >= 0)
        {
            runtime.dup2 (savedFds.at (fd), fd);
            runtime.close (savedFds.at (fd));
        }
        else
        {
            runtime.close (fd);
            SetStdHandle (standardHandleIds.at (fd), standardHandles.at (fd));
        }
    }

    return pid;
}

bool Session::openRelays()
{
    static constexpr double maximumPeriodMilliseconds { 1.0 };

    stdio.onBytesReady = [this] (int numRead)
    {
        if (numRead < 0)
        {
            jam::MessageManager::callAsync ([this]
            {
                if (const auto pid { shell.load (std::memory_order_acquire) }; pid > 0)
                    runtime.kill (pid, hangupSignal);
            });
        }
        else
        {
            triggerAsyncUpdate();
        }
    };

    sizes.prepare (bufferSize);
    sizeReader.onBytesReady = [this] (int)
    {
        sizes.writeFromHandle (sizePipe.get());
        triggerAsyncUpdate();
    };

    const auto isStdioOpen { stdio.open (nullptr, bufferSize, maximumPeriodMilliseconds) };
    const auto isSizeReaderOpen { sizeReader.open (sizePipe.get(), nullptr, bufferSize, maximumPeriodMilliseconds) };

    if (shellProcess != nullptr)
    {
        const auto isShellExitOpen { openShellExit (shellProcess.get()) };
        return isStdioOpen and isSizeReaderOpen and isShellExitOpen;
    }

    jam::MessageManager::callAsync ([this]
    {
        releaseTerminal();
    });

    return isStdioOpen and isSizeReaderOpen;
}

bool Session::openShellExit (HANDLE processHandle)
{
    shellExit.onReady = [this] (int)
    {
        jam::MessageManager::callAsync ([this]
        {
            handleShellExit();
        });
    };

    const auto isOpen { shellExit.open (nullptr, processHandle) };

    if (isOpen)
        shellExit.arm();

    return isOpen;
}

void Session::handleShellExit()
{
    shellExit.close();
    shellProcess.reset();
    const auto currentShell { shell.load (std::memory_order_acquire) };

    if (currentShell > 0)
    {
        bool isWatched { false };
        const auto nextProcessId { static_cast<DWORD> (runtime.cygwinInternal (getWindowsProcessId, currentShell)) };

        if (nextProcessId != 0 and nextProcessId != shellProcessId)
        {
            std::unique_ptr<void, decltype (&CloseHandle)> nextProcess { OpenProcess (SYNCHRONIZE, FALSE, nextProcessId), &CloseHandle };

            if (nextProcess != nullptr and openShellExit (nextProcess.get()))
            {
                shellProcessId = nextProcessId;
                shellProcess = std::move (nextProcess);
                isWatched = true;
            }
        }

        if (not isWatched)
            releaseTerminal();
    }
}

void Session::releaseTerminal()
{
    const auto currentShell { shell.exchange (-1, std::memory_order_acq_rel) };

    if (currentShell > 0)
    {
        [[maybe_unused]] const auto pgidResult { runtime.setpgid (0, currentShell) };
        [[maybe_unused]] const auto sidResult { runtime.setsid() };
        int status { 0 };
        runtime.waitpid (currentShell, &status, noHang);
    }
}

Winsize Session::getWinsize (int64_t packed)
{
    const auto unpacked { jam::TerminalWinsize::unpack (packed) };

    return { static_cast<unsigned short> (unpacked.rows), static_cast<unsigned short> (unpacked.cols),
             static_cast<unsigned short> (unpacked.pixelWidth), static_cast<unsigned short> (unpacked.pixelHeight) };
}

void Session::setWinsize()
{
    static constexpr int setWindowSize { ('T' << 8) | 2 };
    static constexpr int windowChangeSignal { 28 };

    sizes.applyPendingData ([this] (const char* data, int size)
    {
        int consumed { 0 };

        for (; consumed + static_cast<int> (sizeof (int64_t)) <= size; consumed += static_cast<int> (sizeof (int64_t)))
        {
            const auto winsize { getWinsize (static_cast<int64_t> (jam::ByteOrder::littleEndianInt64 (data + consumed))) };
            runtime.ioctl (master, setWindowSize, &winsize);
        }

        if (consumed > 0)
        {
            if (const auto pid { shell.load (std::memory_order_acquire) }; pid > 0)
                runtime.kill (pid, windowChangeSignal);
        }

        return consumed;
    });
}

int Session::readMasterPipe (const Runtime& runtime, int master, HANDLE masterPipe, char* data, int maxBytes)
{
    int numRead { 0 };
    int64_t result { 0 };

    do
    {
        result = runtime.read (master, data + numRead, static_cast<size_t> (maxBytes - numRead));
        numRead += static_cast<int> (jam::Utilities::findMaximum (int64_t { 0 }, result));

        if (result > 0 and numRead < maxBytes)
            numRead += jam::Utilities::findMaximum (0, jam::ByteFIFO::read (masterPipe, data + numRead, maxBytes - numRead));
    }
    while (result > 0 and numRead < maxBytes);

    const auto isDrained { result < 0 and *runtime.errorNumber() == wouldBlock };
    return numRead > 0 ? numRead : (isDrained ? 0 : -1);
}

void Session::run()
{
    static constexpr int setNonBlocking { static_cast<int> (0x8004667eu) };
    static constexpr short dataToRead { 1 };
    static constexpr int noTimeout { -1 };
    static constexpr unsigned int numPolled { 1u };

    if (openShell())
    {
        int isNonBlocking { 1 };
        runtime.ioctl (master, setNonBlocking, &isNonBlocking);
        const auto masterPipe { reinterpret_cast<HANDLE> (runtime.getOsfhandle (master)) };

        if (not openRelays())
        {
            if (const auto pid { shell.load (std::memory_order_acquire) }; pid > 0)
                runtime.kill (pid, hangupSignal);
        }

        const auto readMaster = [this, masterPipe] (char* data, int maxBytes)
        {
            return readMasterPipe (runtime, master, masterPipe, data, maxBytes);
        };

        Pollfd readiness { master, dataToRead, 0 };

        for (int numRead { 0 }; numRead >= 0;)
        {
            const auto numReady { runtime.poll (&readiness, numPolled, noTimeout) };
            const auto isInterrupted { numReady < 0 and *runtime.errorNumber() == interruptedCall };
            numRead = numReady > 0 ? stdio.writeFromDevice (readMaster) : (isInterrupted ? 0 : -1);
        }
    }

    jam::MessageManager::getInstance()->stopDispatchLoop();
}
