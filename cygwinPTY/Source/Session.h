/**
 * @file Session.h
 * @brief Event-driven Cygwin and MSYS2 pseudo-terminal bridge relaying stdio, window sizes, and shell exit to `empty`.
 */
#pragma once

#include "Runtime.h"

/**
 * @class Session
 * @brief Hosts one Cygwin or MSYS2 shell in a PTY and relays stdio, resize frames, and `exec`-safe exit events.
 *
 * A blocking `Runtime::waitpid` thread can deadlock Cygwin signal and `exec` teardown.
 * Watching only the initial Win32 process handle drops the PTY early when `exec` swaps the Win32 image.
 * `Session` pairs a runtime pthread (`masterReader`) with a `jam::SerialContext::Source` (`shellExit`) on the Win32 handle.
 * When that handle signals, `handleShellExit()` queries `CW_CYGWIN_PID_TO_WINPID` for the active Cygwin PID.
 * If `exec` created a new Win32 PID for the shell, `Session` re-arms `shellExit` on the new handle.
 * Otherwise `releaseTerminal()` detaches the helper from the PTY and reaps the child with `WNOHANG`.
 * That detach lets the master pipe reach EOF and stop the message dispatch loop cleanly.
 *
 * Construct `Session` after starting `jam::MessageManager` and checking `Runtime::isLoaded()`.
 * Run the dispatch loop until `run()` stops it, and destroy `Session` before `Runtime`.
 *
 * @code{.cpp}
 * Session session { runtime, sizeHandle, packedWinsize, bufferSize, shellArguments };
 * jam::MessageManager::getInstance()->runDispatchLoop();
 * @endcode
 *
 * @see Runtime, jam::TerminalCygwinTTY
 */
class Session : private jam::AsyncUpdater
{
public:
    /**
     * @brief Stores session configuration, adopts @p sizeHandle, and starts the `masterReader` runtime pthread.
     *
     * @param sessionRuntime  Loaded Cygwin or MSYS2 runtime table that outlives this `Session`.
     * @param sizeHandle      Win32 pipe handle carrying packed 64-bit `jam::TerminalWinsize` frames; `Session` owns it.
     * @param packedWinsize   Initial terminal dimensions from `jam::TerminalWinsize::pack()`.
     * @param newBufferSize   Byte capacity for `sizes` and both `stdio` relay rings; must satisfy `newBufferSize` \> 0.
     * @param shellArguments  Command vector with the shell executable path at index `0`.
     * @pre `sessionRuntime.isLoaded()` is `true` and `shellArguments` is not empty.
     */
    Session (const Runtime& sessionRuntime, HANDLE sizeHandle, int64_t packedWinsize, int newBufferSize, jam::Strings shellArguments);

    /**
     * @brief Joins `masterReader`, terminates any remaining shell with `SIGKILL`, and closes `master`.
     *
     * Reverse member destruction then closes `shellExit`, `sizeReader`, `stdio`, `shellProcess`, and `sizePipe` via RAII.
     */
    ~Session() override;

private:
    /**
     * @brief Writes pending host stdin bytes to `master` and applies queued resize frames from `sizes`.
     *
     * Runs on the `jam::MessageManager` thread after `stdio` or `sizeReader` calls `triggerAsyncUpdate()`.
     * Calls `triggerAsyncUpdate()` again when `Runtime::write` reports a partial write, `EAGAIN`, or `EINTR`.
     */
    void handleAsyncUpdate() override;

    /**
     * @brief Opens the PTY on `masterReader` and copies slave output to stdout until EOF or error.
     *
     * Sets `master` non-blocking, opens `stdio`, `sizeReader`, and `shellExit`, and polls `master` without timeout.
     * Each wake drains `Runtime::read` before `jam::ByteFIFO::read` on the Win32 pipe to preserve runtime echo order.
     * Stops the `jam::MessageManager` dispatch loop before returning.
     */
    void run();

    /**
     * @brief Allocates the PTY pair, sets `FD_CLOEXEC` and `TIOCSCTTY`, and spawns the shell.
     *
     * Closes the slave descriptor in the helper before returning so slave EOF arrives when the shell closes.
     *
     * @return `true` when `openpty`, `TIOCSCTTY`, and `spawnShell()` succeed; `false` otherwise.
     */
    bool openShell();

    /**
     * @brief Spawns the shell with descriptors `0..2` bound to @p slave, then restores helper standard descriptors.
     *
     * Sets `FD_CLOEXEC` on saved helper descriptors so the child inherits only @p slave on `0..2`.
     * When `dup` fails on a standard descriptor, closes the temporary slot and restores its Win32 standard handle.
     *
     * @param slave  Slave PTY descriptor from `openpty`.
     * @return       Positive Cygwin PID of the spawned shell, or a non-positive value on failure.
     */
    int spawnShell (int slave) const;

    /**
     * @brief Opens `stdio`, `sizeReader`, and the initial `shellExit` process watcher.
     *
     * Posts `releaseTerminal()` to the message thread when the shell exited before `OpenProcess` acquired a handle.
     *
     * @return `true` when all active relays and watchers open; `false` otherwise.
     */
    bool openRelays();

    /**
     * @brief Reads complete 8-byte little-endian `TerminalWinsize` frames from `sizes` and updates `master`.
     *
     * Applies each complete frame via `TIOCSWINSZ` and sends one `SIGWINCH` to `shell`.
     * Leaves trailing partial bytes in `sizes` for the next update.
     */
    void setWinsize();

    static constexpr int hangupSignal { 1 };           ///< Cygwin `SIGHUP` (`1`), ignored in the helper and sent to `shell` on host stdin EOF.
    static constexpr int wouldBlock { 11 };            ///< Cygwin `EAGAIN` (`11`), returned by non-blocking PTY I/O when no data or space waits.
    static constexpr int interruptedCall { 4 };        ///< Cygwin `EINTR` (`4`), returned when a signal interrupts `poll` or `write`.
    static constexpr int backgroundReadSignal { 21 };  ///< Cygwin `SIGTTIN` (`21`), ignored so terminal group handoff never stops the helper.
    static constexpr int backgroundWriteSignal { 22 }; ///< Cygwin `SIGTTOU` (`22`), ignored so `tcsetpgrp` and `ioctl` never stop the helper.
    static constexpr int setDescriptorFlags { 2 };     ///< Cygwin `F_SETFD` (`2`) command code for `Runtime::fcntl`.
    static constexpr int closeOnExec { 1 };            ///< Cygwin `FD_CLOEXEC` (`1`) descriptor flag that prevents inheritance across `exec`.
    static constexpr int getWindowsProcessId { 18 };   ///< `cygwin_internal` `CW_CYGWIN_PID_TO_WINPID` (`18`) query code mapping Cygwin PID to Win32 PID.
    static constexpr int noHang { 1 };                 ///< Cygwin `WNOHANG` (`1`) flag for non-blocking `Runtime::waitpid` calls.

    /**
     * @brief Stores @p spawned, ignores terminal job-control signals, sets foreground group ownership, and opens `shellProcess`.
     *
     * @param slave    Slave PTY descriptor open during `openShell()`.
     * @param spawned  Positive Cygwin PID from `spawnShell()`.
     */
    void configureSpawnedShell (int slave, int spawned);

    /**
     * @brief Assigns `shellExit.onReady` and arms `shellExit` on @p processHandle.
     *
     * Sets `shellExit.onReady` before every `shellExit.open()` call because `Source::open()` moves the callback.
     *
     * @param processHandle  Win32 `SYNCHRONIZE` handle for the active shell process image.
     * @return               `true` when `shellExit.open()` succeeds and arms the wait; `false` otherwise.
     */
    bool openShellExit (HANDLE processHandle);

    /**
     * @brief Checks a signaled `shellProcess` on the message thread to separate Cygwin `exec` from shell exit.
     *
     * Closes `shellExit` and queries `CW_CYGWIN_PID_TO_WINPID` for `shell`.
     * Re-arms `shellExit` when `exec` created a new Win32 PID for `shell`, or calls `releaseTerminal()` on exit.
     */
    void handleShellExit();

    /**
     * @brief Detaches the helper from the controlling PTY and reaps the exited shell without blocking.
     *
     * Exchanges `shell` with `-1`, then calls `setpgid`, `setsid`, and `waitpid` with `noHang`.
     * Ignores `-1` results (`ESRCH`, `EPERM`, `ECHILD`) because concurrent child exit can race teardown.
     */
    void releaseTerminal();

    /**
     * @brief Reads available PTY output from @p master and its Win32 @p masterPipe into @p data.
     *
     * Calls `Runtime::read` before `jam::ByteFIFO::read` on @p masterPipe in each pass to keep runtime echo ordered.
     *
     * @param runtime     Loaded Cygwin or MSYS2 runtime table.
     * @param master      Non-blocking PTY master descriptor.
     * @param masterPipe  Win32 pipe handle of @p master from `Runtime::getOsfhandle`.
     * @param data        Destination byte buffer that `stdio` owns.
     * @param maxBytes    Maximum byte count to copy into @p data.
     * @return            Positive byte count read, `0` when drained (`EAGAIN`), or `-1` on EOF or error.
     */
    static int readMasterPipe (const Runtime& runtime, int master, HANDLE masterPipe, char* data, int maxBytes);

    /**
     * @brief Unpacks a 64-bit `jam::TerminalWinsize` value into a Cygwin `Winsize` record.
     *
     * @param packed  Packed terminal dimensions from the command line or `sizePipe`.
     * @return        `Winsize` struct for `openpty` or `TIOCSWINSZ`.
     */
    static Winsize getWinsize (int64_t packed);

    const int bufferSize;                                                                  ///< Byte capacity shared by `sizes` and both `stdio` relay rings.
    const Runtime& runtime;                                                                ///< Borrowed reference to the caller-owned Cygwin or MSYS2 runtime table.
    const std::unique_ptr<void, decltype (&CloseHandle)> sizePipe;                         ///< Owned Win32 pipe handle that receives packed resize frames from `empty`.
    const jam::Strings arguments;                                                          ///< Shell executable path and arguments passed at construction.
    const Winsize startSize;                                                               ///< Initial PTY dimensions unpacked at construction.
    int master { -1 };                                                                     ///< POSIX master PTY descriptor, or `-1` before `openShell()` succeeds.
    std::atomic<int> shell { -1 };                                                         ///< Active Cygwin shell PID, or `-1` before spawn and after `releaseTerminal()`.
    DWORD shellProcessId { 0 };                                                            ///< Win32 PID that `shellExit` watches for the active Cygwin `shell`.
    std::unique_ptr<void, decltype (&CloseHandle)> shellProcess { nullptr, &CloseHandle }; ///< Owned Win32 `SYNCHRONIZE` handle for `shellProcessId`.
    jam::ByteFIFO sizes;                                                                   ///< Ring buffer holding packed 64-bit resize frames for `setWinsize()`.
    jam::StdioServer stdio;                                                                ///< Asynchronous Win32 stdin and stdout relay between the host and `master`.
    jam::AsyncOutputStream sizeReader;                                                     ///< Readiness watcher that copies bytes from `sizePipe` into `sizes`.
    jam::SerialContext::Source shellExit;                                                  ///< Wait source that signals on the message thread when `shellProcess` exits.
    void* masterReader { nullptr };                                                        ///< Cygwin pthread handle running `run()`, joined in `~Session()`.
};
