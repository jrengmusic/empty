/**
 * @file Runtime.h
 * @brief Dynamic POSIX symbol table and ABI records for Cygwin and MSYS2 runtime DLLs on Windows.
 */
#pragma once
#include <jam.h>

/**
 * @struct Winsize
 * @brief Terminal grid and pixel dimensions matching the POSIX `struct winsize` ABI of Cygwin and MSYS2.
 *
 * `empty-cygwinPTY` builds with MSVC and cannot include Cygwin system headers.
 * `Session` unpacks `jam::TerminalWinsize` into `Winsize` for `Runtime::openpty` and `Runtime::ioctl`.
 *
 * @see Session
 */
struct Winsize
{
    unsigned short rows;        ///< Terminal height in character cell rows.
    unsigned short cols;        ///< Terminal width in character cell columns.
    unsigned short pixelWidth;  ///< Viewport width in physical pixels.
    unsigned short pixelHeight; ///< Viewport height in physical pixels.
};

/**
 * @struct Pollfd
 * @brief File descriptor and event bitmasks matching the POSIX `struct pollfd` ABI of Cygwin and MSYS2.
 *
 * `Session` passes `Pollfd` to `Runtime::poll` to wait on the PTY master without Cygwin headers.
 *
 * @see Runtime::poll
 */
struct Pollfd
{
    int descriptor;        ///< POSIX file descriptor that `Runtime::poll` monitors.
    short requestedEvents; ///< Bitmask of readiness events that the caller requests.
    short returnedEvents;  ///< Bitmask of readiness events that the runtime reports.
};

/**
 * @class Runtime
 * @brief Dynamically loads `msys-2.0.dll` or `cygwin1.dll` and binds the POSIX entry points for `Session`.
 *
 * Native MSVC binaries cannot link Cygwin or MSYS2 import libraries because CRT startup and signal tables conflict.
 * `Runtime` opens the DLL at run time, runs `msys_dll_init` or `cygwin_dll_init`, and binds each required symbol.
 *
 * Construct one `Runtime` per `empty-cygwinPTY` process and check `isLoaded()` before constructing `Session`.
 * Keep `Runtime` alive until `Session` destruction finishes.
 *
 * @code{.cpp}
 * const Runtime runtime { jam::File { "C:/msys64/usr/bin/msys-2.0.dll" } };
 *
 * if (runtime.isLoaded())
 * {
 *     Session session { runtime, sizeHandle, packedWinsize, bufferSize, arguments };
 * }
 * @endcode
 *
 * @see Session, jam::DynamicLibrary
 */
class Runtime
{
public:
    /**
     * @brief Opens @p file, runs its Cygwin or MSYS2 initialiser, and resolves every function pointer.
     *
     * Any missing export leaves its pointer at `nullptr`, so `isLoaded()` returns `false`.
     *
     * @param file  Absolute path to `msys-2.0.dll` or `cygwin1.dll`.
     */
    explicit Runtime (const jam::File& file);

    /**
     * @brief Reports whether the runtime DLL opened and every required function pointer resolved.
     *
     * Check `isLoaded()` before calling any function pointer on this instance.
     *
     * @return `true` when every function pointer member is non-null; `false` otherwise.
     */
    bool isLoaded() const noexcept;

    int (*openpty) (int*, int*, char*, const void*, const Winsize*) { nullptr }; ///< Binds `openpty` to allocate a master and slave PTY pair with initial `Winsize`.
    int (*ioctl) (int, int, ...) { nullptr };                                    ///< Binds `ioctl` to set the controlling terminal, non-blocking mode, and window size.
    int (*fcntl) (int, int, ...) { nullptr };                                    ///< Binds `fcntl` to set `FD_CLOEXEC` on master, slave, and saved stdio descriptors.
    int64_t (*read) (int, void*, size_t) { nullptr };                            ///< Binds `read` to drain slave output and terminal echo from the PTY master.
    int64_t (*write) (int, const void*, size_t) { nullptr };                     ///< Binds `write` to forward host stdin bytes to the PTY master.
    int (*close) (int) { nullptr };                                              ///< Binds `close` to release POSIX file descriptors inside the runtime.
    int (*dup) (int) { nullptr };                                                ///< Binds `dup` to save helper stdio descriptors around `spawnv`.
    int (*dup2) (int, int) { nullptr };                                           ///< Binds `dup2` to bind the PTY slave onto standard descriptors `0..2` for `spawnv`.
    int (*spawnv) (int, const char*, const char* const*) { nullptr };            ///< Binds `spawnv` to start the shell process without `fork`.
    int (*kill) (int, int) { nullptr };                                          ///< Binds `kill` to send `SIGHUP`, `SIGWINCH`, and `SIGKILL` to the shell.
    void (*(*signal) (int, void (*) (int))) (int) { nullptr };                   ///< Binds `signal` to ignore terminal job-control signals in the helper process.
    int (*setpgid) (int, int) { nullptr };                                       ///< Binds `setpgid` to assign the shell process group and detach on exit.
    int (*tcsetpgrp) (int, int) { nullptr };                                     ///< Binds `tcsetpgrp` to assign foreground terminal control to the shell group.
    int (*setsid) () { nullptr };                                                ///< Binds `setsid` to detach the helper from its controlling PTY on shell exit.
    uintptr_t (*cygwinInternal) (int, ...) { nullptr };                          ///< Binds `cygwin_internal` to map Cygwin PIDs to Win32 PIDs across `exec`.
    int (*waitpid) (int, int*, int) { nullptr };                                 ///< Binds `waitpid` to reap the exited shell without blocking during terminal release.
    int (*pthreadCreate) (void**, const void*, void* (*) (void*), void*) { nullptr }; ///< Binds `pthread_create` to run the master poll loop on a runtime pthread.
    int (*pthreadJoin) (void*, void**) { nullptr };                              ///< Binds `pthread_join` to join the master reader pthread during teardown.
    int (*poll) (Pollfd*, unsigned int, int) { nullptr };                        ///< Binds `poll` to wait until the PTY master descriptor has data.
    int* (*errorNumber) () { nullptr };                                          ///< Binds `__errno` to read thread-local `errno` without hitting MSVC's `errno` macro.
    uintptr_t (*getOsfhandle) (int) { nullptr };                                 ///< Binds `_get_osfhandle` to get the Win32 pipe handle of the PTY master.

private:
    jam::DynamicLibrary library; ///< Owns the loaded runtime DLL handle for the lifetime of `Runtime`.
};
