# SPRINT-LOG.md

**Project:** EVE — Embeddable Viewport Endpoint
**Repository:** /Users/jreng/Documents/Poems/dev/eve
**Started:** 2026-08-30

**Purpose:** Long-term context memory across sessions. Tracks completed work, debts paid, and debts deferred to the inter-sprint ledger (`DEBT.md`). Written by PRIMARY agents only when ARCHITECT explicitly requests.

---

## ⚠️ CRITICAL RULES

**AGENTS BUILD CODE FOR ARCHITECT TO TEST**
- Agents build/modify code ONLY when ARCHITECT explicitly requests
- ARCHITECT tests and provides feedback
- Agents wait for ARCHITECT approval before proceeding

**AGENTS NEVER RUN GIT COMMANDS**
- Write code changes without running git commands
- Agent runs git ONLY when user explicitly requests
- **When committing:** Always stage ALL changes with `git add -A` before commit

**SPRINT-LOG WRITTEN BY PRIMARY AGENTS ONLY**
- **COUNSELOR** writes to SPRINT-LOG
- Only when user explicitly says: `"log sprint"`
- No intermediate summary files
- Latest sprint at top, keep last 5 entries

**⚠️ NEVER REMOVE THESE RULES**

---

<!-- SPRINT HISTORY STARTS BELOW -->
<!-- Latest sprint at top, oldest at bottom -->
<!-- Keep last 5 sprints, rotate older to git history -->

## SPRINT HISTORY

## Sprint: empty Native Terminal, GUI Prompt, Style Parity, Cygwin PTY Exit, Adversary Audit, and Doxygen Pass ✅

**Date:** 2027-01-01
**Duration:** multi-session.

### Agents Participated
- CONDUCTOR (main session, agy): Built and executed `PLAN-empty-native-terminal.md`, `PLAN-gui-prompt-and-frecency.md`, `PLAN-selectable-prompt-and-listing-text.md`, and `jam/PLAN-blessed-shared-object.md`; debugged `SharedObject`, `StyleManager`, standalone glass/resize, and `empty-cygwinPTY` exit; validated all 83 adversary findings via Design by Contract Filter; updated `jam/modules.md` (`C1`); logged sprint.
- ORACLE (Telecaster Web | Gemini | 2027-01-01): Audited 6 code-mode adversary slices (`ADVERSARY-empty-native-terminal.md`, 83 findings `F1`–`F83`).
- CONDUCTOR (Telecaster): Executed the post-audit Doxygen pass across all 33 hand-authored headers in `eve`, `jam`, and `end`, and verified zero Doxygen warnings via `ninja -C Builds/Debug doxygen` in `eve` and `end`.
- Engineer: Implemented the `EVE` to `empty` rename, GUI-layer `EmptyStyle` prompt and listing materialisation, `cd` frecency and silent switch, `jam::GitConfig`/`jam::IgnoreRules`/`jam::GitDocument::parseStatus`, `jam::SharedObject`/`jam::Properties` simplification, `Component::sendStyleChanged`, `Session` `shellExit` exit handling, and all 71 resolved adversary findings; deleted 4 completed plans and `ADVERSARY-empty-native-terminal.md`.
- Librarian: Verified `msys2-3.5.4` `msys_dll_init()` `incyg` blocking `waitpid` hang (`dcrt0.cc`, `wait.cc`, `sigproc.cc`), `_P_OVERLAY` `exec` `dwProcessId` ordering (`spawn.cc`, `external.cc`), `setsid()` `close_ctty()` (`syscalls.cc`), and `FD_CLOEXEC` (`fhandler/pty.cc`).
- Housekeeper (`caroline`): UMI discovery, read-only `git-status` evidence, and `lane: "git"` `commit-push` across `jam`, `eve`, and `end`.
- Instrumentalist (`caroline`): `whatdbg` live exit/shutdown traces and post-audit `cast cast/spell.md --debug` build (exit 0, 0 errors, 0 warnings).

### Files Modified (46 audit-resolved + sprint scope across eve, jam, and end)
- `D:/Poems/dev/eve/Source/EmptyProcessor.{h,cpp}`, `EmptyTerminalProcessor.{h,cpp}`, `EmptyStyle.{h,cpp}`, `EmptyView.{h,cpp}`, `ShellIntegration.{h,cpp}` — Renamed `EVE` to `empty`, moved native prompt and `ls` enrichment to selectable `TextEditor` / `ReflowDocument` lines via `EmptyStyle`, added `cd` frecency and silent `cd` switch (`\x1b[2000~`), unified `isFileUri`, and resolved `F1`–`F11`, `F13`–`F17`, `F21`–`F29`.
- `D:/Poems/dev/eve/cygwinPTY/Source/Runtime.{h,cpp}`, `Session.{h,cpp}`, `Main.cpp` — Replaced deadlocking `waitpid` pthread with event-driven `jam::SerialContext::Source shellExit` (`CW_CYGWIN_PID_TO_WINPID` `exec` re-arming via `openShellExit`), `FD_CLOEXEC`, `setpgid`/`setsid`/`waitpid(..., WNOHANG)`, and resolved `F39`–`F42`, `F45`–`F47`.
- `D:/Poems/dev/eve/Source/layout/`, `Source/shell/`, `cast/`, `project-info.md`, `README.md`, `AGENTS.md`, `SPEC.md`, `PLAN-Grand-Scheme.md` — Renamed product metadata, icons, `gfx` theme rules, shell hooks, and synced docs (`F30`–`F37`).
- `D:/Poems/dev/jam/jam_core/`, `jam_data_structures/`, `jam_document/`, `jam_events/`, `jam_git/`, `jam_graphics/`, `jam_gui_basics/`, `jam_audio_processors/`, `jam_terminal/`, `jam_tui/`, `modules.md` — Simplified `SharedObject`/`Properties`, added `GitConfig` (`F72`, `F73`, `F80`), `IgnoreRules` (`F70`, `F79`, `F81`), `GitDocument::parseStatus` (`F69`, `F74`–`F78`), `Component::sendStyleChanged`, `StyleSheet::registerDocument`, `TextEditor` selectable materialisation (`F49`–`F51`), `TerminalBuffer::Slot` (`F66`), `TerminalProcessor::setPromptStartAfterScroll` (`F62`), Windows resize/glass and `stopLoop()` fixes, `ConsoleView` migration (`F48`), and `modules.md` registration (`C1`).
- `D:/Poems/dev/end/Source/plugins/Nexus.{h,cpp}`, `cast/identifiers.md`, `Source/generated/Identifiers.{h,cpp}`, `README.md`, `ARCHITECTURE.md`, `SPEC.md` — Renamed hosted plugin identity from `EVE` to `empty` (`F38`).
- Completed plans deleted (`F37`): `eve/PLAN-empty-native-terminal.md`, `eve/PLAN-gui-prompt-and-frecency.md`, `eve/PLAN-selectable-prompt-and-listing-text.md`, `jam/PLAN-blessed-shared-object.md`.

### Alignment Check
- [x] BLESSED principles followed
- [x] NAMES.md adhered
- [x] MANIFESTO.md principles applied

### Problems Solved
- **Native GUI prompt and `ls` enrichment (`EmptyStyle`):** Replaced shell round-trip prompts with stateless GUI-layer `StyleSheet::registerDocument` materialisation so prompt headers, prefixes, and `ls` icons/git badges are ordinary selectable `TextEditor` text.
- **Virgin-machine `cd` frecency and silent `cd`:** Stored ranked directory frecency in `~/.cache/empty/frecency` via atomic `File::replaceWithData` and wired `_em_cd` (`\x1b[2000~<path>\a`) with in-place `OSC 7` refresh.
- **Standalone Windows exit and `exec` preservation (`cygwinPTY/Source/Session.cpp`):** Replaced blocking `waitpid` pthread (blocked under `msys_dll_init()` `incyg`) with `jam::SerialContext::Source shellExit`, `openShellExit()` re-arming across `_P_OVERLAY` `exec`, `FD_CLOEXEC`, `releaseTerminal()`, and `MessageManagerNative_windows::stopLoop()` `wakeUp()`.
- **Standalone resize and glass surface (`jam_ComponentPeer_windows.cpp`, `jam_PluginEditor.cpp`):** Removed nested `WS_CHILD` `HWND` and gated `WS_THICKFRAME`/`DefWindowProcW` resize checks on `hasNativeFrame`.
- **Adversary audit and Doxygen pass:** Resolved 71 of 83 findings plus `C1` (`jam/modules.md`), rejected 12 with code citations (`F12`, `F18`, `F19`, `F20`, `F43`, `F44`, `F55`, `F57`, `F64`, `F65`, `F68`, `F83`), verified clean `cast cast/spell.md --debug` build (0 errors, 0 warnings), and completed Doxygen across all 33 hand-authored headers with 0 warnings in `eve` and `end`.

### State for Continuation
- None — sprint fully closed, nothing open.

### Debts Paid
- None

### Debts Deferred
- `DEBT-20261105T000000` — Windows runtime verification of WIC `em preview` and Windows keyboard focus (unchanged).

---

## Sprint: Cygwin PTY Exec Session, Overlapped Write Isolation, Debug/Release Isolation, Audit, and Doxygen Pass ✅

**Date:** 2026-12-30
**Duration:** one session.
**Scope (ARCHITECT):**
- Verify `RFC-cygwin-pty-exec-session.md` (`exec zsh` `can't set tty pgrp: invalid argument`) and fix it.
- Investigate `cdcd%` / `%` echo leak and active prompt lag on `cd`.
- Isolate Debug builds from Release builds across `eve` and `end` (`"DEBUG IS DEBUG, RELEASE IS RELEASE. FIX IT"`).
- Write `RFC-msys2-native-prompt-conpty-echo.md` documenting the `zoxide` + `oh-my-posh` ConPTY `transfer_input` root cause.
- `/audit`, post-audit doxygen pass, `/log`, commit and push.

### Agents Participated
- CONDUCTOR: built `PLAN-cygwin-pty-exec-session.md`, validated every Engineer edit and Auditor finding, wrote `RFC-msys2-native-prompt-conpty-echo.md`, synced root docs, wrote all header doxygen blocks, and logged this sprint.
- Engineer: implemented Steps 1 and 2, Debug/Release isolation, ephemeral ODE capture and cleanup, all Slice 1 and Slice 2 audit fixes, and deleted completed `PLAN-cygwin-pty-exec-session.md`.
- Auditor: 1 pre-plan Goldfish review (`5` findings) and 3 post-code Goldfish slices (`34` findings).
- Librarian: verified `msys-2.0.dll` exports (`waitpid`, no `waitid`), Cygwin `setpgid`/`setsid` rules (`winsup/cygwin/syscalls.cc:3356-3387,1215-1232`), and ConPTY `transfer_input` (`winsup/cygwin/fhandler/pty.cc:2660-2667,4469-4785`).
- Housekeeper (`caroline`): UMI/project discovery, git evidence, and commit/push operations.
- Instrumentalist (`caroline`): Release `cygwinPTY` builds and archive packs (`13/13`, 0 errors, 0 warnings).

### Files Modified (22 total)
eve (13):
- `cygwinPTY/Source/Runtime.{h,cpp}` — replaced `cygwinInternal` with `waitpid` (`msys-2.0.dll` ordinal 1642) and updated doxygen.
- `cygwinPTY/Source/Session.{h,cpp}` — replaced `shellProcess` / `shellExit` with `waitShell()` on `shellThread` (`std::atomic<int> shell`, `const releaseTerminal`, bounded `~Session()` teardown with `killSignal`, fast-exit `spawned` fix) and updated doxygen.
- `Source/windows/eve-cygwinPTY v0.0.1 Windows.zip` — rebuilt and packed Release `eve-cygwinPTY.exe`.
- `Source/ShellIntegration.{h,cpp}` — delegated `getOrCreateCygwinPty` to `jam::ZipFile::getOrCreateUncompressed` under `<CAST_CYGWIN_PTY_HASH>/`, narrowed constant scopes, removed `cygwinPtyStamp` usage, and updated doxygen.
- `Source/shell/eve` — converted MSYS2 `/<drive>` paths in-shell in `_eve_cwd` (`${rest:-/}`), renamed zsh read-only `status` to `code`, guarded `${TMUX:-}` and `${BASH_SOURCE[0]:-}`, fixed `";expect="` match, and used `base64 --decode`.
- `cast/files.md` — deleted orphaned `cygwin pty stamp` row.
- `RFC-msys2-native-prompt-conpty-echo.md` — new RFC documenting MSYS2 ConPTY `transfer_input` re-echoes and prompt lag with `zoxide` and `oh-my-posh`.
- `SPEC.md`, `README.md`, `DEBT.md`, `CLAUDE.md` — synced docs to codebase SSOT and ASD-STE100.
- `carol/SPRINT-LOG.md` — this entry (oldest entry rotated out to keep 5).

jam (4):
- `jam_terminal/tty/native/jam_TerminalCygwinTTY_windows.{h,cpp}` — added owned `MemoryBlock writeBuffer` preallocated in `open()`, removed `numWriting` shadow state, switched `write()` and `close()` to `HasOverlappedIoCompleted`, narrowed file-local constants, removed `#include <windows.h>`, added namespace banners, and updated doxygen.
- `jam_core/zip/jam_ZipFile.{h,cpp}` — extracted `ZipFile::getOrCreateUncompressed` with atomic `.staging` extraction and `moveFileTo` promotion, plus doxygen.

end (5):
- `Source/plugins/Nexus.{h,cpp}` — made `getOrCreatePlugin()` `static`, delegated to `jam::ZipFile::getOrCreateUncompressed` under `<CAST_PLUGINS_HASH>/`, omitted restated defaults, named `waitForever`, and updated doxygen.
- `Source/Main.{h,cpp}` — returned `false` from `ENDApplication::isServer()` under `#if JAM_DEBUG`, named `noWaitMilliseconds`, and updated doxygen.
- `cast/files.md` — deleted orphaned `plugins stamp` row.

### Alignment Check
- [x] BLESSED principles followed
- [x] NAMES.md adhered
- [x] MANIFESTO.md principles applied
- [x] Post-audit `cygwinPTY` Release build compiled `jam_core`, `jam_terminal`, and `eve-cygwinPTY.exe` clean (`13/13`, 0 errors, 0 warnings) and packed `Source/windows/eve-cygwinPTY v0.0.1 Windows.zip`.
- [x] All ephemeral ODE `Logger::write` diagnostics removed before `/audit`.

### Problems Solved
- **`exec zsh` broke `tcsetpgrp` (`EINVAL`).** `Session` watched one Win32 process handle (`shellProcess`), which signaled when Cygwin `exec` replaced the Win32 image and triggered `releaseTerminal()`. `Session::waitShell()` now tracks the Cygwin PID via `runtime.waitpid` on `shellThread`, verified clean at runtime.
- **Overlapped input write collision in `TerminalCygwinTTY`.** `tty->write (input)` (`Source/EVETerminalProcessor.cpp:798`) and `tty.write (reply)` (`jam_TerminalProcessor.cpp:146`) shared one `writeOverlapped` and `numWriting` counter without owning the buffer. `TerminalCygwinTTY` now owns a preallocated `MemoryBlock writeBuffer` and uses `HasOverlappedIoCompleted`.
- **Debug/Release lock and server collision on Windows.** `ShellIntegration::getOrCreateCygwinPty` and `Nexus::getOrCreatePlugin` overwrote shared unversioned binaries locked by Release `END.exe`, and Debug `END.exe` attached to Release's `serverLock`. Both now unpack atomically into `<hash>/` directories via `jam::ZipFile::getOrCreateUncompressed`, and Debug `ENDApplication::isServer()` returns `false`.
- **Root cause of `cdcdcd%` / prompt lag isolated.** Wire capture (`EVE VST.ode`) and `winsup/cygwin/fhandler/pty.cc:2660-2667,4469-4785` proved `msys-2.0.dll` activates ConPTY and runs `transfer_input` on native Win32 `oh-my-posh.exe` and `zoxide.exe`. Disabling both in `zshrc` confirmed zero leaks and zero lag. Captured in `RFC-msys2-native-prompt-conpty-echo.md`.
- **Audit fixes (`34/34` resolved).** Fixed `openShell()`/`waitShell()` fast-exit race, zsh `status` read-only collision and `/d` root path in `Source/shell/eve`, atomic zip staging in `jam::ZipFile::getOrCreateUncompressed`, orphaned stamp rows, constant scopes, default arguments, and root docs sync.

### State for Continuation
- None — sprint fully closed, nothing open.

### Debts Paid
- None

### Debts Deferred
- `DEBT-20261105T000000` — Windows WIC `eve preview` and Windows keyboard focus runtime checks remain deferred by ARCHITECT.

---

## Sprint: Peer Keyboard Focus With JUCE Parity, Finder Open Lag, Audit, and Doxygen Pass ✅

**Date:** 2026-12-25
**Duration:** one session. The start time is not recorded.
**Scope (ARCHITECT):**
- *"regression with eve, finder component. trigger with ctrl+f open the menu window, but i must click to get keyboard focus"*, *"CROSSPLATFORM"*.
- *"contract: JUCE PARITY. IDENTICAL API, DROP IN REPLACEMENT. dont implement half ass. DESIGN BY /contract"*.
- *"why now opening finder there's lag, sometimes 1-2s. previously it was subsecond"*, *"build permission granted. NO REGRESSION"*.
- `/audit`, then `/log`.

### Agents Participated
- CONDUCTOR: the plan `PLAN-peer-keyboard-focus.md`, the read of each Engineer change and of each finding, the root documents, all doxygen blocks, this log.
- Engineer: Steps 1 to 6 of the plan, and the audit fixes.
- Auditor: one review of the plan, then six slices of the `/audit`.
- Housekeeper (`caroline`): module discovery and git evidence.
- Instrumentalist (`caroline`): the Debug builds and the `scout` profiles.

### Files Modified (45 total)
eve (19):
- `Source/EVEView.{h,cpp}`: `showMenu` (`EVEView.cpp:999`) opens the Finder menu in the component tree of the terminal root with `PopupMenu::Options::withParentComponent`. `invokeSink` (`:1069`) is corrected.
- `SPEC.md`, `README.md`, `CLAUDE.md`, `DEBT.md`, `PLAN-Grand-Scheme.md`, `PLAN-finder-0-tracker.md`: the text agrees with the code.
- `PLAN-peer-keyboard-focus.md`: new.
- `PLAN-finder-3-anywhere.md`, `PLAN-finder-model.md`, `PLAN-index-lane.md`: deleted, because their objectives are complete.
- `benchmark/finder-open-sample*.md`, `benchmark/finder-open-debug-sample*.md`: new. Manifests, reports and samples of the lag. The Debug report has 380 MB, over the GitHub limit, so `.gitignore` excludes it.
- `carol/SPRINT-LOG.md`: this entry. The oldest entry leaves the log, because the log keeps five entries.

jam (26):
- `jam_gui_basics/windows/jam_ComponentPeer.{h,cpp}`, `native/jam_ComponentPeer_mac.mm`, `native/jam_ComponentPeer_windows.cpp`, `components/jam_Component.{h,cpp}`: the JUCE model of the peer focus, the activation and the modal input attempt.
- `jam_gui_basics/menus/jam_PopupMenuWindow.{h,cpp}`, `mouse/jam_MouseInputSource.h`: audit fixes and doxygen.
- `jam_core/threads/jam_ThreadPoolJobs.h`, `jam_core/document/jam_Document.{h,cpp}`, `jam_core/document/jam_DirectoryDocument.cpp`: the lag.
- `jam_core/threads/jam_ChildProcess.{h,cpp}`, `jam_core/native/jam_ChildProcess_{posix,windows}.cpp`, `jam_core/native/jam_RangedDirectoryIterator_windows.cpp`, `jam_core/xml/jam_Xml.cpp`, `jam_finder/finder/jam_FinderIndex.{h,cpp}`, `jam_fuzzy/finder/jam_FuzzyFinder.cpp`, `jam_markdown_graphics/document/jam_DocumentLoader.cpp`: audit fixes.
- `cast/data_structures.md`, `generated/jam_DataStructures.{h,cpp}`: the duplicate `view` row is deleted.

### Alignment Check
- [x] BLESSED principles followed
- [x] NAMES.md adhered
- [x] MANIFESTO.md principles applied
- [x] The Debug build after the last change has no error and no warning (46 of 46 steps). The four formats linked (Standalone, VST, VST3, AU).
- [x] The doxygen target gives no warning for the headers of this sprint.

### Problems Solved
- **The Finder needed a click for the keyboard focus.** JAM commit `0608a1a62` added the JUCE check `peer->isFocused()` to `Component::grabKeyboardFocus`, but JAM had no peer focus model. Now one value tells which macOS peer has the focus, and Windows asks the system. The Finder menu is a child of the terminal root, so its window stays the key window.
- **The Finder opened with a lag of 1 to 2 s.** JAM commit `34ff787aa` counted the unfinished jobs over the whole job map at each add and each removal, so the cost was quadratic. `ThreadPoolJobs::unfinishedRows` replaces the count. `DirectoryDocument::read` no longer decodes the cached paths one code point at a time. In Debug, for three opens on the home directory, `handleAsyncUpdate` went from 35,164 ms to 1,814 ms on the message thread, and `CacheJob::runJob` from 2,009 ms to 169 ms.
- **The linker reported a duplicate symbol `Id::view`.** The row was in two tables of JAM.
- **A callback could delete a component during a change of its bounds, focus or visibility.** `Component` now keeps its UUID and tests it after each virtual call.
- **Audit.** Each finding with a contract clause is fixed. Rejected after a read: A4, A5, C6, D8, D "Needs 3", F item 3, the `reinterpret_cast` at `jam_RangedDirectoryIterator_windows.cpp:47`, and each finding that is only a line count.
- **The JAM working tree also holds the JSON work of a parallel session:** `jam_JsonDocument`, `jam_JsonWriter`, `jam_JsonFilterResults`, `cast/core.md`, `generated/jam_Core`. This sprint did not change or audit it. The 11 doxygen warnings of the target are in `jam_JsonFilterResults.h` and `jam_JsonWriter.h`.

### State for Continuation
- None — sprint fully closed, nothing open.

### Debts Paid
- None

### Debts Deferred
- `DEBT-20261105T000000`: Windows build and runtime test. It now includes the keyboard focus. The changes in the Windows files of this sprint are not compiled.

---
## Sprint: Visual Shape Row in the Terminal Tree ✅

**Date:** 2026-12-23
**Duration:** one session
**Scope:** the `eve` part of `end` Sprint 120. ARCHITECT: *"both lane must work IDENTICALLY. SSOT. eve standalone is eve's. eve hosted at end, is end's"*.

### Agents Participated
- CONDUCTOR: validated the change, corrected `SPEC.md`, logged the sprint.
- Engineer: implemented the row.
- Auditor: the `TextEditor` and key path slices of `end` Sprint 120.
- Housekeeper and Instrumentalist (`caroline`): git evidence and the Debug build.

### Files Modified (3 plus this log)
- `Source/layout/parameters.md` — the `visualMode` row.
- `SPEC.md` — the rule for a repeated shape key, `numRepeats`, and the status bar in the `open` mode.
- `CMakeLists.txt` — generated by `cast`.
- `carol/SPRINT-LOG.md` — this entry. The oldest entry leaves the log, because the log keeps five entries.

### Alignment Check
- [x] BLESSED principles followed
- [x] NAMES.md adhered
- [x] MANIFESTO.md principles applied
- [ ] ARCHITECT's runtime test of the mode keys is open.

### Problems Solved
- **The host and the standalone set the visual shape in two ways.** Both now write the `visualMode` row. EVE's own keys write it in the standalone. END's commands write it when END hosts EVE.
- **Checks.** The Debug build gives no error and no warning.

### State for Continuation
- The prefix rows of the standalone work only in the terminal mode. The prefix of END works in each mode.
- A repeated shape key goes back to the default mode. A host write of the same shape changes nothing (`SPEC.md`).

### Debts Paid
- None

### Debts Deferred
- None

---
## Sprint: Winsize on the Alternate Screen, Display Sans, Off-Thread Markdown Load, Third Audit, and Doxygen Pass ✅

**Date:** 2026-12-23
**Duration:** one session, from 2026-12-22 to 2026-12-23. The start time is not recorded.
**Scope (ARCHITECT):**
- *"[1] The MoltenVK endFrame crash on vim exit is not traced. The restored fence wait can be its fix. fix this [2] i think there's wrong logic on winsize when switching from alternate screen to normal."*
- *"ensure Display family we're using are the latest, get from dev/fonts/ - swap font for markdown default to Diplay sans - fix this: there's a noticeable lag rendering markdown especially with large loc. ~500ms-1s until fully rendered"*
- *"[] /audit [] fix audit findings, design by /contract [] build hygiene [] comprehensive doxygen pass, but not with housekeeper. i want YOU, CONDUCTOR to do it. [...] [] update PLAN/TODO jam-clean-room-juce [] /log commit and push"*

### Agents Participated
- CONDUCTOR: the briefs, the read of each Engineer change and of each finding, 1 to 2 line fixes, the root documents, the JAM plan and tracker, all doxygen blocks, this log.
- Engineer: the winsize change, `DocumentLoader`, the font files and the font rows, and the audit fixes in two groups (loader; view).
- Auditor: three slices of the `/audit` (loader and preview; view and winsize; fonts and documents). The first run stopped, because each call to the `ling` MCP server got no answer. The second run used reads and `saw` only.
- Housekeeper (`caroline --mcp`): git evidence and the commits.
- Instrumentalist (`caroline --mcp`): the Debug builds.

### Files Modified (31 total)
eve (14):
- `Source/EVEView.{h,cpp}`: `documentLoader` loads the `markdownFile` row. `addMarkdown` shows the finished load. `clearEphemerals` holds the one order of removal of the components and their styles. `invokeSink` tests the sink one time.
- `Source/layout/style.css`: the `--text*` and `--textMono*` faces are Display Sans and Display Sans Mono. `--Markdown--codeFontId` names `--textMono`.
- `Source/fonts/DisplaySans{Book,Medium,Bold}.ttf`, `Source/fonts/DisplaySansMono{Book,Medium,Bold}.ttf`: new.
- `project-info.md`, `CMakeLists.txt` (generated), `SPEC.md`, `CLAUDE.md`: the text agrees with the code.
- `carol/SPRINT-LOG.md`.

jam (17):
- `jam_markdown_graphics/document/jam_DocumentLoader.{h,cpp}` (new), `jam_markdown_graphics/jam_markdown_graphics.{h,cpp}`: one object reads and parses a file on a worker thread, for the finder preview and for the markdown panel.
- `jam_markdown_graphics/component/jam_FilePreviewComponent.{h,cpp}`: the component no longer reads files.
- `jam_finder/finder/jam_PreviewPane.{h,cpp}`: the pane uses `DocumentLoader` in place of its own jobs.
- `jam_markdown/document/jam_MarkdownDocument.{h,cpp}`: `getDocuments` returns the documents with the validation result, and stops between two slices when its caller exits.
- `jam_core/threads/jam_ThreadPoolJobs.h`: a finished job does not hold back a waiting job.
- `jam_gui_basics/widgets/jam_TextEditor.{h,cpp}`: the alternate screen does not change the winsize. The winsize takes its width from the terminal area.
- `jam_gui_basics/layout/jam_Viewport.cpp`: `getWheelAxisDelta`.
- `PLAN-jam-clean-room-juce.md`, `TODO-jam-clean-room-juce.md`, `modules.md`: state of Stage 8, and the module row.

### Alignment Check
- [x] BLESSED principles followed
- [x] NAMES.md adhered
- [x] MANIFESTO.md principles applied
- [x] The Debug build after the last code change has 0 errors and 0 warnings. The four formats linked (Standalone, VST, VST3, AU).
- [x] The doxygen target of JAM and EVE prints no warning.
- [ ] No Release build ran. CONDUCTOR did not run EVE after these changes, and did not measure the markdown lag again.

### Problems Solved
- **MoltenVK `endFrame` crash on a vim exit** (item 3 of the last entry). The cause was an open command encoder without a render pass: the geometry cache ended the pass and did not always start it again. `jam` `0e07d4861` already holds the correction (`jam_VulkanGeometryCache.h`, the pass always resumes). The proof is a read of the MoltenVK 1.4.1 source against the stack of ARCHITECT. The crash was not made again at runtime.
- **Winsize on the alternate screen.** The event of `Id::alternateScreen` wrote a new winsize, because the width depended on the visible scroll bar. Each entry and each exit of a TUI program thus sent a resize to the program and to the shell. The scroll bar now always takes its width, and the event writes no winsize.
- **Display fonts.** All bundled faces are equal to the latest builds in `dev/display-fonts`. `dev/fonts` holds older files.
- **Markdown font.** The default is Display Sans, and Display Sans Mono for code. The Display Serif faces stay in the bundle for a theme on disk.
- **Lag of a long markdown file.** The view read and parsed the whole file on the message thread. `DocumentLoader` does it on a worker thread. The old view stays until the documents arrive, and the editor lays out 32 lines in each message.
- **Third `/audit`.** 21 findings, all resolved:
  - `ThreadPoolJobs`: when the message thread removed a finished job before its worker returned, the next job never started. The preview or the panel then loaded nothing until its owner closed.
  - A replaced or closed load now stops between two slices. An invalid text is parsed one time, not two times.
  - The worker has a stack of 8 MiB, because the markdown parser calls itself for each nested block.
  - A cut preview ends at a complete line, so a cut character or a cut table row does not hide the preview.
  - Markdown code used Display Mono, and no row read the `--textMono` faces.
  - `SPEC.md` and `CLAUDE.md`: the statements about the loader, the winsize, the fonts and the focus are corrected to the code.

### State for Continuation
- **1.** The runtime test of `PLAN-terminal-prefix-keys.md` (`## Tests`, line 343) is open. The keys `escape` and `i` of the finder modes are not tested with a real keyboard.
- **2.** `PLAN-eve-juce-free.md` Step 46 is open: a saved JUCE DAW session, the plugin validators, the DAW matrix, gates G4 to G8. After the report, check the Step 46 line in `jam/TODO-jam-clean-room-juce.md`.
- **3.** The theme on disk wins over the new font default. `~/.config/end/eve/theme.md` (Release) has the Display Serif rows (`:962-976`). `~/.config/dev/eve/theme.md` (Debug) has the Display Sans rows, but it was written before the change of the markdown code font. Delete the file to get the new default.
- **4.** No Windows build ran. The Windows branches of F114, F121, F192, F195, F209, F210, F214, F224, F232 and F239 are correct by read only. The archive in `Source/windows` is dated 2026-11-24, and the build on Windows replaces it.
- **5.** `~/.config/end/eve/display.md` has the old `## keys` table without the column `layer`, and its version is equal to the default. A Release build reports it until the file is deleted.
- **6.** The installed AU, VST and VST3 are older than the fixes of the last two entries. Restart a host before a test of a new build.
- **7.** `~DocumentLoader` waits for a running load. A markdown load stops between two slices, but it cannot stop during the first parse of the whole text.
- **8.** `jam/TODO-jam-clean-room-juce.md` keeps the off-thread VBlank pipeline open. It needs a new plan.
- **9.** Under END, the prefix layer has its own rows in `keys.md`, and `end` is not changed (Stage 9).
- **10.** The `ling` MCP server gave no answer to the three Auditors for 14 minutes. Its processes were idle, so the server waited and did not compute. The cause is not traced.
- **11.** A future host can use the finder for other lists, for example a picker of nvim through the terminal protocol. The component contract is ready. The host is not built.

### Debts Paid
- None

### Debts Deferred
- `DEBT-20261105T000000`: Windows runtime test of the image preview (unchanged).
