# empty — JAM Audio Plugin Project

---

## Project Identity

| Field | Value |
|-------|-------|
| **Name** | empty |
| **Type** | JAM Audio Plugin — Effect (Fx) |
| **Version** | 0.0.1 (`project-info.md`, `## index`, `@versionString`) |
| **Stack** | C++17, JAM framework, Vulkan renderer. No JUCE |
| **Formats** | Standalone, VST, VST3, AU (`project-info.md`, `## plugin format`) |
| **Platforms** | macOS 11.0+ (x86_64 + arm64), Windows 11 22H2+ (MSVC, clang-cl) |
| **Root** | `/Users/jreng/Documents/Poems/dev/eve` (macOS), `D:/Poems/dev/eve` (Windows) |

---

## Current State

**Last Sprint:** see the top entry of `carol/SPRINT-LOG.md`. Active documents: `PLAN-Grand-Scheme.md` (founding architecture RFC, Phases 1–3 complete) and `RFC-msys2-native-prompt-conpty-echo.md` (Windows ConPTY echo/lag RFC). Completed plans are deleted.

**Active ODE:** None.

**Active Debt:** `DEBT-20261105T000000` (Windows runtime test).

**Architecture rulings:** `SPEC.md` (Core Principles 7–10, State Model, Architecture Constraints) and `PLAN-Grand-Scheme.md` (amendments 2026-10-27 in §0, §3.9, §8). Read them before any change to state, parameters, threads, or the clock.

---

## Layer Order & Key Source Dirs

1. **JAM modules.** The rows of `project-info.md`, `## modules`, in link order, with the dependencies of each module. The `module` block of `../jam/cast/jam.cast` adds each one as an `INTERFACE` library. Source: `../jam/`.
2. **empty application.** One static library holds the shared code. The `plugin` block of `../jam/cast/jam.cast` makes one target per format from it, with the sources of `jam_plugin_client`.

| Path | Role |
|------|------|
| `Source/EmptyProcessor.h/.cpp` | Plugin entry, state serialisation (one `jam::AudioModel` tree with the terminal Model child), MASTER BYPASS parameter, `## prompt` validation rules, `Id::cwd` forwarding, `prepareToPlay` → `terminalProcessor.prepare()` |
| `Source/EmptyTerminalProcessor.h/.cpp` | Terminal chain on its own clock (`jam::VirtualDevice`): TTY (`jam::TerminalUnixTTY`, `jam::TerminalCygwinTTY`, `jam::TerminalWindowsTTY`), input lane, decoder (`jam::TerminalProcessor`), row ring (`jam::TerminalBuffer`), record (`jam::Swap`), terminal `jam::Model`, `gitPool` (`jam::GitDocument::parseStatus`), `gitWatcher`, prompt snapshots (`Id::prompts`), and directory frecency |
| `Source/EmptyStyle.h/.cpp` | Stateless GUI-layer document materialiser registered via `StyleSheet::registerDocument`: builds selectable `## prompt` headers/prefixes and decorates `file://` listing runs with themed icons and Git status glyphs |
| `Source/ShellIntegration.h/.cpp`, `Source/shell/` | Shell integration: hook scripts (`zsh`, `bash`, `powershell`), `Source/shell/em` (pure-shell `_em_cwd`, `em`), shell arguments, environment (`ZDOTDIR`, `ENV`, `cmd.exe` `PROMPT`), silent `cd` switch helper, and `getOrCreateCygwinPty` |
| `Source/TerminalMemoryTTY.h/.cpp` | Record and replay of a TTY, for the profile builds |
| `cygwinPTY/` | Pty helper (`empty-cygwinPTY`) for MSYS2 and Cygwin shells on Windows, with its own `project-info.md`. `Session` tracks the Cygwin shell across `exec` via `shellExit` (`jam::SerialContext::Source`), `handleShellExit`, and `releaseTerminal` |
| `Source/EmptyView.h/.cpp` | Plugin editor: theme, component registry, view construction, `EmptyStyle::registerStyle` binding, silent `cd`/frecency `TextEditor::setKeyBytes`, ephemeral `imagePreview` overlay bound to `getImagesState()`, `FinderComponent` popup, `DocumentLoader` Markdown view, and terminal event dispatch |
| `../jam/jam_finder/finder/` | Finder (JAM module): `FinderComponent` (`SearchPane`, `ListPane`, `PreviewPane`) and `FinderIndex` |
| `Source/generated/` | CAST output: `ProjectInfo.h`, `Identifiers.*`, `Files.*`, `Generated.h`, `PluginMetadata.cpp` (do not edit) |
| `Source/layout/` | Layout and style documents: `default-empty.md`, `component.md`, `parameters.md`, `style.css`, `SettingsLayout.html`. `default-empty.md` gives `display.md`. `style.css` gives `theme.md` (`:root`, `.appearance`, `.metrics`, `.icons`, `@font-face`, `.markdown`, plus `.DARK` overrides) |
| `Source/buttons/`, `Source/icons/`, `Source/fonts/` | Button SVGs, app icon, bundled faces (`project-info.md`, `## layout glob`, row `symbols`) |

---

## Key Docs

| Document | Role | Status |
|----------|------|--------|
| `SPEC.md` | Normative specification (0.0.1) | Present |
| `PLAN-Grand-Scheme.md` | Architecture, evidence, non-negotiables | Present |
| `ARCHITECTURE.md` | System architecture | Not present |
| `project-info.md` | SSOT for build metadata | Present |
| `carol/SPRINT-LOG.md` | Cross-session work log | Present |
| `DEBT.md` | Inter-sprint debt ledger | Present |

---

## Doxygen

| Library | Index | Status |
|---------|-------|--------|
| empty (project) | `docs/xml/index.xml` | Present. Regenerate: `ninja -C Builds/Debug doxygen`. The target also regenerates the index of JAM |
| JAM | `../jam/docs/xml/index.xml` | Present |

KANJUT and CIUM are not used by `empty`. Their indexes are not listed. `../JUCE/docs/xml/index.xml` is a reference only: no `empty` source uses JUCE.

Query `ling` first, or read the index and compound XML, before any `saw` search. See the `doxygen-protocol` skill.

---

## Build

1. `project-info.md` is the SSOT. `CMakeLists.txt` is generated from it by CAST. Do not edit `CMakeLists.txt` by hand.
2. Regenerate and build: `cast cast/spell.md --debug`.
3. Build directories: `Builds/Debug`, `Builds/Release`.
4. The JAM build blocks (modules, plugin formats, bundles, shaders, binary data) are fences of `../jam/cast/jam.cast`. `cast/spell.md` binds them into `cast/cmake.cast`.
5. Compiler and linker flags: `project-info.md`, `## compile option` and `## link option`. A Release build uses link time optimisation when the compiler supports it.
6. Property lists: `## au components`, `## property list` and `## standalone property list` give `AU-Info.plist`, `Plugin-Info.plist` and `Standalone-Info.plist`.
7. Shaders: glslc compiles `*.vert`, `*.frag`, `*.comp` of `../jam/resources/shaders` to `*.spv`, with dependency tracking.
8. Release signing: each format in the `signFormats` row of `cast/signing.md` is signed with `codesign`, and AAX with `wraptool`.
9. Ignore LSP errors that come from a module file outside its unity build. The compiler is the truth.

---

**Rock 'n Roll!**
**JRENG!**
