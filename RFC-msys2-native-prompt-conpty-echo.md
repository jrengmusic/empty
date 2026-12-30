# RFC — Windows MSYS2 ConPTY Typeahead Echo Leak and Prompt Lag With `zoxide` and `oh-my-posh`
Date: 2026-12-30
Status: open
Author: CONDUCTOR
Targets: `C:/Users/jreng/.config/zsh/zshrc`, `Source/shell/eve`, `Source/ShellIntegration.cpp`

## Problem Statement

Running MSYS2 `zsh` in `END.exe` / `EVE` on Windows produces two defects during tab startup and `cd` commands when `oh-my-posh` and `zoxide` are active in `C:/Users/jreng/.config/zsh/zshrc:178-187`:

1. **Repeated typeahead echo leaks (`cdcdcd%`, `ccdcd%`, `cd%`).** Typing `cd` before the prompt finishes prints `cd` multiple times followed by zsh's inverted `%` (`PROMPT_SP`) above the new prompt, while `zsh` ZLE receives only the single typed `cd`.
2. **Active prompt lag (~500–970 ms per `cd`).** Every `cd` stalls visibly before the active prompt renders.

Observed terminal output from ARCHITECT:
- Initial report: *"when i typed faster than cd, sometimes the bytes leaked? repeatedly? even when i dont type that fast, sometimes it left with at least `%` before the active prompt at new cwd changed"*
- Screenshot 1 (`Screenshot 2026-12-30 210138.png`): `ccdcd%` above `╭─ end` with `╰─ cd` at the prompt.
- Screenshot 2 (`Screenshot 2026-12-30 220307.png`): `d%` on `cd ednd` and `cdcd%` on `cd eve`.
- Screenshot 3 (`Screenshot 2026-12-30 221611.png`): `cdcdcd%` on tab open and `cd%` after `> cd end`.
- Isolation test (ARCHITECT): *"enable again. no issue with disabling"* — disabling `oh-my-posh` and `zoxide` in `C:/Users/jreng/.config/zsh/zshrc:178-187` eliminated both the echo leaks and the lag completely.

## Research Summary

1. **Wire-level capture in `C:/Users/jreng/Desktop/EVE VST.ode` (ephemeral ODE `Logger::write` at `EVETerminalProcessor::addInput`, `TerminalCygwinTTY::write`, and `TerminalProcessor::setTokens`).**
   - EVE sent each typed byte once: `97855649.092` `addInput 1 63` → `97855653.051` `cygwinWrite 1 63`; `97855737.995` `addInput 1 64` → `97855747.993` `cygwinWrite 1 64`.
   - Before any `zshrc` change, a single `cd end` (`97855196 → 97856168`, `972 ms` total) triggered three ConPTY activation sequences (`CSI 6n` `1b5b366e` → `CSI ?1004h CSI m CSI ?25h` → `CSI ?9001l CSI ?1004l`) at `97855541.513`, `97855728.236`, and `97855961.683`.
   - After `c` echoed once (`97855663.984`), the second ConPTY activation emitted `6364` (`cd`) at `97855790.916` (`cursor.x` moved from `1` to `3`). `zsh` `PROMPT_SP` then ran at `97855819.153`, saw `cursor.x == 3`, wrapped, and left `ccd%` in history. The third ConPTY activation emitted `6364` (`cd`) again at `97856148.652`.
   - Tab startup also emitted two `CSI 6n` probes and a ConPTY init/teardown cycle (`98841591.693`, `98841652.697`, `98841677.800`, `98841777.952`).

2. **Root cause in Cygwin/MSYS2 (`winsup/cygwin/fhandler/pty.cc` and `termios.cc`).**
   - **Echo #1 (POSIX line discipline):** `winsup/cygwin/fhandler/termios.cc:633-635` echoes each typed byte once to `echo_w` while `ECHO` is on during command execution and `precmd`.
   - **ConPTY activation on native Win32 children:** `winsup/cygwin/fhandler/pty.cc:4727-4751` (`fhandler_pty_slave::setup_for_non_cygwin_app`) calls `setup_pseudoconsole()` whenever `disable_pcon` is false and `term_has_pcon_cap(envblock)` is true, even when `fd 0` (`stdin`) is redirected to `/dev/null` or a pipe (`pty.cc:4749-4751`).
   - **Repeated `cd` echoes via `transfer_input`:** When ConPTY activates, `fhandler_pty_master::write()` (`pty.cc:2660-2667`) calls `accept_input()` and `fhandler_pty_slave::transfer_input(tty::to_nat, from_master, ...)` (`pty.cc:4469-4640`), writing unread `cd` into ConPTY's input pipe (`to_slave_nat`). Windows ConPTY has `ENABLE_ECHO_INPUT` enabled by default and echoes `cd` to its output pipe. When the native child exits without reading stdin, `cleanup_for_non_cygwin_app()` (`pty.cc:4781`) calls `transfer_input(tty::to_cyg, ...)` to read `cd` back out via `ReadConsoleInputA` and return it to Cygwin's slave pipe (`from_master`). Every subsequent native Win32 child before ZLE reads `from_master` repeats this round-trip, adding one extra `cd` echo per spawn (`cdcdcd%`) while delivering only 2 bytes (`cd`) to ZLE.
   - **No master-side suppression API:** `pty.cc:4473-4483` only skips `transfer_input(tty::to_nat)` when a Cygwin slave holds the `TTY_SLAVE_READING` event inside `read()`. Neither EVE nor `eve-cygwinPTY` has a master-side ioctl or API to suppress `transfer_input` while keeping ConPTY enabled.

3. **Measured delay breakdown (`EVE VST.ode:180-193`, `cd eve` with `oh-my-posh` and `zoxide` hooks redirected):**
   - `141–163 ms`: `oh-my-posh.exe` transient prompt in `zle-line-finish` (`99156335 → 99156498`). Keys typed here do not echo because ZLE still holds `ECHO` off.
   - `94–104 ms`: `zoxide.exe query eve` (`99156520 → 99156624`). POSIX `ECHO` is on here; any key typed during this window echoes once and causes zsh `PROMPT_SP` to wrap and leave `d%` / `cd%`.
   - `31–80 ms`: `_eve_cwd` in `Source/shell/eve` spawning `cygpath -m "$PWD"` (fixed in `Source/shell/eve:19-36` using pure-shell `/x/...` conversion; pending rebuild into `EVE.dll`).
   - `186–342 ms`: `oh-my-posh.exe` prompt and git status rendering (`99156655 → 99156997`). Keys typed here are erased by `oh-my-posh`'s `\r CSI J`.
   - `2–3 ms`: EVE `addInput → cygwinWrite`.

4. **Confirmed isolation test (`C:/Users/jreng/.config/zsh/zshrc:178-187`).**
   - Gating `oh-my-posh` and `zoxide` behind `if false` in `C:/Users/jreng/.config/zsh/zshrc` eliminated all echo leaks and prompt lag (ARCHITECT: *"enable again. no issue with disabling"*).

## Principles and Rationale

- **Deterministic (MANIFESTO D):** Unread typeahead must reach ZLE once without ConPTY re-echoing it onto the scrollback stream.
- **Explicit and Bound (MANIFESTO E, B):** Interactive native Win32 TUIs (`nvim.exe`, `claude.exe`, `fzf.exe`, `opencode.exe`) require Windows Console / ConPTY (`GetConsoleMode`, `ReadConsoleInputW`, VT modes); disabling ConPTY globally breaks those tools (`pty.cc:4732-4733`).
- **Lean (MANIFESTO L):** Prompt and `cd` hooks run on every command; spawning native Win32 processes synchronously on every prompt adds 500–970 ms of overhead on Windows MSYS2.

### Options

1. **Option A — Use MSYS2/pure-zsh prompt and `cd` on Windows (replace native Win32 `oh-my-posh.exe` and `zoxide.exe` in `C:/Users/jreng/.config/zsh/zshrc` on `OPERATING_SYSTEM == "windows"`).**
   - A pure-zsh prompt (using MSYS2 `/usr/bin/git` or async git status) and builtin `cd` (or a Cygwin/MSYS2-compiled binary) never call `setup_for_non_cygwin_app` (`pty.cc:4727`).
   - Eliminates 100% of `setup_pseudoconsole()` spawns, `transfer_input` re-echoes (`cdcdcd%`), and `zoxide.exe` / `oh-my-posh.exe` lag (~600 ms) while keeping ConPTY fully enabled for interactive native Win32 TUIs (`nvim.exe`, `claude.exe`, `fzf.exe`, `opencode.exe`).
   - Trade-off: Windows prompt theme is rendered by pure zsh (or a Cygwin-linked prompt binary) instead of native Win32 `oh-my-posh.exe`; `zoxide` jump (`z`) is either explicit (`z`) instead of overriding `cd` or compiled against MSYS2/Cygwin.

2. **Option B — Cache static init scripts and run `oh-my-posh` / `zoxide` asynchronously or opt-in on Windows (`C:/Users/jreng/.config/zsh/zshrc`).**
   - Cache `oh-my-posh init zsh` and `zoxide init zsh` to static `.zsh` files regenerated only when config changes (eliminates the two native Win32 spawns at tab startup that caused `cdcdcd%`).
   - Bind `zoxide` to `z` instead of overriding `cd` so builtin `cd` finishes in <1 ms (eliminating the `94 ms` `ECHO`-on window that causes `cd%`), and disable `oh-my-posh` transient prompt on Windows (saves `163 ms`).
   - Trade-off: `oh-my-posh.exe` still spawns once per prompt (`~190–340 ms`) and still triggers `setup_pseudoconsole()` on `precmd`.

3. **Option C — Set `MSYS=disable_pcon` in `ShellIntegration::getShellEnvironment` (`Source/ShellIntegration.cpp:111-143`).**
   - Disables `setup_pseudoconsole()` globally (`pty.cc:4732`), eliminating all `transfer_input` re-echoes (`cdcdcd%`) for all native Win32 children.
   - Trade-off: **Breaks interactive native Win32 Console TUIs** (`nvim.exe`, `claude.exe`, `fzf.exe`, `opencode.exe`) inside MSYS2 `zsh` because they receive anonymous pipes instead of a Windows Console. Does not remove the ~500 ms `oh-my-posh.exe` + `94 ms` `zoxide.exe` execution time or the single-char `d%` echo during `zoxide.exe`.

4. **Rejected — Redirecting `</dev/null 2>/dev/null` on `oh-my-posh` and `zoxide` hooks.**
   - Tested in this session and refuted by both runtime observation (`Screenshot 2026-12-30 221611.png`: `cdcdcd%`) and `winsup/cygwin/fhandler/pty.cc:4749-4751`, which calls `setup_pseudoconsole()` even when `fd 0` is `/dev/null`.

## Scaffold

None.

## BLESSED Compliance Checklist
- [ ] Bounds  - [ ] Lean  - [ ] Explicit  - [ ] SSOT
- [ ] Stateless  - [ ] Encapsulation  - [ ] Deterministic

## Open Questions

1. **Windows prompt and `cd` strategy:** Choose Option A (pure-zsh / MSYS2 prompt + builtin `cd` on Windows), Option B (cached init scripts + `z` instead of `cd` + no Windows transient prompt), or Option C (`MSYS=disable_pcon`, accepting broken native Win32 Console TUIs). Settled by ARCHITECT.
2. **Ownership of the fix:** Confirm whether the Windows `zshrc` change executes in a MACHINIST dotfiles sprint (`~/.config/zsh/zshrc`) rather than inside `eve`. Settled by ARCHITECT.

## Handoff Notes

- `Source/shell/eve:19-36` already replaces the `cygpath -m "$PWD"` subprocess in `_eve_cwd` with pure-shell `/x/...` conversion (saving `31–80 ms` per prompt once `EVE.dll` is rebuilt).
- `C:/Users/jreng/.config/zsh/zshrc:178-187` was restored to its original state after the isolation test confirmed zero issues with `oh-my-posh` and `zoxide` disabled.
- All ephemeral ODE `Logger::write` calls used to collect `C:/Users/jreng/Desktop/EVE VST.ode` were removed before `/audit`.
