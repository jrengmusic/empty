# RFC — Preserve Cygwin PTY Session Across `exec`
Date: 2026-12-30
Status: Ready for CONDUCTOR handoff
Author: MACHINIST
Targets: `cygwinPTY/Source/Session.h`, `cygwinPTY/Source/Session.cpp`, `cygwinPTY/Source/Runtime.h`, `cygwinPTY/Source/Runtime.cpp`

## Problem Statement

Running `exec zsh` inside `END.exe` on Windows corrupts the active terminal tab. Every keypress prints `can't set tty pgrp: invalid argument` from `zsh-syntax-highlighting`.

Observed terminal output from ARCHITECT after running `exec zsh`:

```text
compinit:570: can't set tty pgrp: no error
_zsh_highlight__function_callable_p:13: can't set tty pgrp: invalid argument
_zsh_highlight_main__type:53: can't set tty pgrp: invalid argument
```

ARCHITECT requested: `"write RFC to eve repo to fix it."`

## Research Summary

1. **Controlling terminal ownership (`cygwinPTY/Source/Session.cpp:41-69`).**
   `Session::openShell()` opens a PTY pair with `runtime.openpty(...)`. It calls `runtime.ioctl (slave, setControllingTerminal, 0)` so `eve-cygwinPTY.exe` becomes the session leader of the PTY. It spawns the shell with `runtime.spawnv (noWait, ...)` (`Session.cpp:95`), sets `setpgid (shell, shell)`, and calls `tcsetpgrp (slave, shell)` (`Session.cpp:60-61`).

2. **Win32 handle exit watch (`cygwinPTY/Source/Session.cpp:62, 136-155`).**
   `Session::openShell()` converts the Cygwin PID `shell` to a Win32 PID via `runtime.cygwinInternal (getWindowsProcessId, shell)` and opens one `SYNCHRONIZE` handle (`shellProcess`). `Session::openRelays()` binds `shellExit` to `shellProcess.get()`. When `shellProcess` signals, `shellExit.onReady` posts `Session::releaseTerminal()` to the message thread. `releaseTerminal()` calls `runtime.setpgid (0, shell)` and `runtime.setsid()`.

3. **Why `releaseTerminal()` exists (`git log -S releaseTerminal`, commit `763304b81ef6ac9ba0379d617e4a44d1030460c9`).**
   `eve-cygwinPTY.exe` holds the controlling terminal of the slave PTY. Calling `releaseTerminal()` on shell exit detaches `eve-cygwinPTY.exe` from the PTY so master reads reach EOF and the helper exits.

4. **Observed live process tree after `exec zsh`.**
   Command: `Get-CimInstance Win32_Process -Filter "Name='zsh.exe' OR Name='eve-cygwinPTY.exe' OR Name='END.exe'"`
   Result:
   - Healthy tabs show `eve-cygwinPTY.exe` as parent of `zsh.exe -l` (for example PID `35400` -> `34624`, `18692` -> `35576`, `31984` -> `29292`).
   - The broken tab shows `eve-cygwinPTY.exe` PID `12456` with no live direct child. A separate `zsh.exe` runs at PID `29660` with dead parent PID `32760` (`Get-Process -Id 32760` returns no process).

5. **Root cause.**
   Cygwin and MSYS2 cannot replace a Win32 process image in place on `exec`. They keep the same Cygwin PID, spawn a new Win32 process (`29660`), transfer the Cygwin PID and descriptors to it, and exit the old Win32 process (`32760`). That Win32 exit signals `shellProcess`. `eve-cygwinPTY.exe` treats the Win32 exit as shell termination and calls `releaseTerminal()`. `setsid()` detaches the session leader from the PTY while the new `zsh.exe` still uses the slave descriptor. Every later `tcsetpgrp()` call from `zsh` fails with `EINVAL`.

6. **Available runtime exports.**
   Command: `C:\msys64\usr\bin\objdump.exe -p C:\msys64\usr\bin\msys-2.0.dll | Select-String -Pattern '\b(waitpid|wait4|cygwin_internal|setsid|tcsetpgrp)\b'`
   Result: `msys-2.0.dll` exports `cygwin_internal` (ordinal `384`), `setsid` (ordinal `1357`), `tcsetpgrp` (ordinal `1531`), `wait4` (ordinal `1641`), and `waitpid` (ordinal `1642`).

## Principles and Rationale

- **SSOT.** The Cygwin runtime is the single source of truth for the lifetime of a Cygwin process. A Win32 `HANDLE` represents one Win32 image instance, not the Cygwin PID across `exec`.
- **Deterministic.** `releaseTerminal()` must run only after the Cygwin process `shell` actually exits, never on an `exec` handoff.
- **Lean and Explicit.** Fix the lifetime check inside `eve-cygwinPTY` (`Runtime` and `Session`) without changing the host protocol in `END` or `EVE`.

### Options

1. **Option A — Wait on the Cygwin PID with `waitpid(shell, &status, 0)` on a runtime pthread.**
   - Bind `waitpid` from `msys-2.0.dll` in `Runtime` (`objdump` confirms export ordinal `1642`).
   - Replace `shellProcess` and `shellExit` (`Session.h:158-160`) with one `runtime.pthreadCreate` thread that calls `waitpid(shell, &status, 0)` (retrying on `EINTR`) and posts `releaseTerminal()` when `waitpid` returns.
   - `waitpid` tracks the Cygwin PID directly, so `exec` never wakes it.
   - Trade-off: adds one blocked pthread per PTY session and requires clean join on host hangup.

2. **Option B — Re-check with `waitpid(shell, &status, WNOHANG)` when `shellExit` fires and re-arm on `exec`.**
   - Bind `waitpid` in `Runtime`. Keep `shellProcess` and `shellExit` (`Session.h:158-160`) with no extra thread.
   - In `shellExit.onReady`, call `waitpid(shell, &status, WNOHANG)`.
   - When `waitpid` returns `0`, query the new Win32 PID with `runtime.cygwinInternal(getWindowsProcessId, shell)`, open the new `SYNCHRONIZE` handle, and re-arm `shellExit`.
   - Call `releaseTerminal()` only when `waitpid` reaps `shell` or returns `-1` (`ECHILD`).
   - Trade-off: must verify under MSYS2 that `cygwin_internal(CW_CYGWIN_PID_TO_WINPID, shell)` already returns the new Win32 PID when the old Win32 handle signals, and handle rapid consecutive `exec` calls.

3. **Option C — Avoid holding the controlling terminal in `eve-cygwinPTY.exe`.**
   - Make the child shell the session leader so `eve-cygwinPTY.exe` never calls `ioctl(slave, TIOCSCTTY, 0)` or `releaseTerminal()`.
   - Rejected as primary path without a spike: `eve-cygwinPTY` uses `spawnv` and `RuntimePadding` (`Main.cpp:3-21`) because `fork()` from a dynamically loaded `msys-2.0.dll` in a native Win32 host is fragile.

## Scaffold

None.

## BLESSED Compliance Checklist
- [ ] Bounds  - [ ] Lean  - [ ] Explicit  - [ ] SSOT
- [ ] Stateless  - [ ] Encapsulation  - [ ] Deterministic

## Open Questions

1. **Shell exit detection mechanism:** Choose Option A (dedicated `waitpid` pthread) or Option B (`shellExit` + `WNOHANG` re-arm), or run a spike to verify Option B's `CW_CYGWIN_PID_TO_WINPID` timing on MSYS2. Settled by ARCHITECT and CONDUCTOR.
2. **Zombie reaping on shutdown:** Confirm whether `Session` must also reap `shell` on host hangup (`Session.cpp:124`) so `waitpid` or the helper destructor cannot block indefinitely when the host closes stdio. Settled by CONDUCTOR during `/goplan`.

## Handoff Notes

- `eve-cygwinPTY.exe` is built from `D:/Poems/dev/eve/cygwinPTY/` and unpacked into `~/.config/end/shell/eve-cygwinPTY.exe` by `ShellIntegration::getOrCreateCygwinPty` (commit `763304b81ef6ac9ba0379d617e4a44d1030460c9`).
- Repro on Windows in `END.exe`: open a `zsh` tab, run `exec zsh`, then type any characters. Fixed behavior: no `can't set tty pgrp` errors, `zsh-syntax-highlighting` works, and typing `exit` closes the tab cleanly.
- `Session::setWinsize()` (`Session.cpp:176`) and host hangup (`Session.cpp:124`) both send signals to the Cygwin PID `shell` via `runtime.kill(shell, ...)`. Because Cygwin preserves the Cygwin PID across `exec`, both calls stay valid after `exec` once `releaseTerminal()` stops firing prematurely.
