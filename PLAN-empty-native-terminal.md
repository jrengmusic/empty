# PLAN: empty Native Terminal Parity and Protocol Rename

**RFC:** `RFC-msys2-native-prompt-conpty-echo.md`
**Date:** 2026-12-30
**BLESSED Compliance:** verified

## Overview
This plan renames `EVE` to `empty` (`empt` FourCC) and replaces `OSC 1337;EVE;` with `OSC 1337;em;`. It implements native `eza`, `zoxide`, and `oh-my-posh` parity inside JAM and `empty` without external tools. Prompt, frecency, and GUI `ls` materialisation share `display.md` and `theme.md` as one configuration SSOT.

## Framework Inventory

### 1. API

| Need | Module | API | Source | Step |
|---|---|---|---|---|
| Loopback TCP listener and client stream | `jam_core` | `jam::StreamingSocket` | `jam/jam_core/network/jam_StreamingSocket.h:19-94` | 8 |
| Atomic file replacement for cache persistence | `jam_core` | `jam::TemporaryFile` | `jam/jam_core/files/jam_TemporaryFile.h:8-43` | 4 |
| Lock-free byte ring across threads | `jam_core` | `jam::ByteFIFO` | `jam/jam_core/containers/jam_ByteFIFO.h:48-95` | 6 |
| Attributed cell row with theme `ColourId` entries and links | `jam_core` | `jam::AttributedString` | `jam/jam_core/text/jam_AttributedString.h:42-220` | 9 |
| Coalesced filesystem change notifications | `jam_events` | `jam::FileWatcher` | `jam/jam_events/files/jam_FileWatcher.h:28-117` | 6 |
| Typed reactive tree and overlay merge | `jam_data_structures` | `jam::Properties`, `Properties::setValuesFrom`, `Properties::addChildrenFrom` | `jam/jam_data_structures/values/jam_Properties.cpp:1550-1577` | 2, 7 |
| Real-time event state machine | `jam_data_structures` | `jam::Model` | `jam/jam_data_structures/model/jam_Model.h:41` | 5, 6 |
| UAX #14 reflow, grid merging, and filesystem link runs | `jam_document` | `jam::ReflowDocument::addGrids`, `addFileLinks`, `isGridLine` | `jam/jam_document/document/jam_ReflowDocument.h:35-188` | 9 |
| Append-only memory-mapped scrollback and live frame store | `jam_document` | `jam::Swap` | `jam/jam_document/document/jam_Swap.h:38-311` | 6, 9 |
| CSS stylesheet parser and `Properties` builder | `jam_web` | `jam::CssDocument` | `jam/jam_web/css/jam_Css.h:250-318` | 2 |
| Markdown config AST, validator, and writers | `jam_markdown` | `jam::ConfigDocument`, `jam::ConfigValidator`, `jam::CssWriter`, `jam::MarkdownWriter` | `jam/jam_markdown/document/jam_ConfigDocument.h:17-65`, `jam_ConfigValidator.h:19-55`, `jam_CssWriter.h:15-31`, `jam_MarkdownWriter.h:34-40` | 2, 7 |
| Audio parameter model and `theme.md` layout loader | `jam_audio_processors` | `jam::AudioModel`, `jam::PluginEditorLayout` | `jam/jam_audio_processors/utilities/jam_AudioModel.h:58`, `jam/jam_audio_processors/layout/jam_PluginEditorLayout.cpp:120-155,680-715` | 2, 5, 7 |
| Icon, colour, font, and metric theme owner | `jam_gui_basics` | `jam::StyleSheet`, `jam::StyleManager` | `jam/jam_gui_basics/lookandfeel/jam_StyleSheet.h:384,727-730`, `jam_StyleManager.h:19-55` | 2, 7, 9 |
| Off-thread document materialisation hook and FlexBox grid layout | `jam_gui_basics` | `jam::TextEditor::setDocumentAttributes`, `jam::TextBlock::setGridRows` | `jam/jam_gui_basics/widgets/jam_TextEditor.h:352`, `jam_TextBlock.cpp:189-213` | 9 |
| VT decoder, `OSC 7`, `OSC 133`, `OSC 1337`, and SGR encoder | `jam_terminal` | `jam::TerminalProcessor`, `jam::TerminalTTY`, `jam::TerminalEncoder` | `jam/jam_terminal/processor/jam_TerminalProcessor.cpp:1309-1439`, `jam_TerminalTTY.h:67`, `jam_TerminalEncoder.h:26-85` | 1, 7, 9 |
| Parallel fuzzy matcher with `history` and `path` schemes | `jam_fuzzy` | `jam::Fuzzy::Finder` | `jam/jam_fuzzy/finder/jam_FuzzyFinder.h:41-107` | 4 |
| Interactive directory browser and fuzzy finder popup | `jam_finder` | `jam::FinderComponent`, `jam::FinderIndex`, `jam::DirectoryListComponent` | `jam/jam_finder/finder/jam_FinderComponent.h:53-83`, `jam_FinderIndex.h:64-234`, `jam_DirectoryListComponent.h:36-53` | 4, 9 |
| In-process Git index, worktree, loose object, and pack reader | `jam_git` | `jam::GitDocument`, `jam::GitValidator` | `jam/jam_git/document/jam_GitDocument.h:12-80`, `jam_GitValidator.h:10-25` | 3, 6 |

### 2. Pattern usage

| Pattern | Exemplar | Use sites | Step |
|---|---|---|---|
| `ByteFIFO` lane + atomic counter + message-thread drain | `eve/Source/EVETerminalProcessor.cpp:216-244,307-383` | `EVETerminalProcessor::addToLane`, `setGridEvents`, `applyCommands`, `applyFinderRequests` | 6 |
| `Function::Map` property dispatch on `terminal` and `finder` trees | `eve/Source/EVEView.cpp:280-286,304-461` | `EVEView::propertyChanged`, `registerTerminalEvents`, `registerFinderEvents`, `end/Source/plugins/Session.cpp:62-108` | 5, 6, 9 |
| Coalesced `FileWatcher` reload on config or worktree changes | `end/Source/config/ConfigModel.h:155-169` | `ConfigModel::startWatcher`, `PluginEditor::fileChanged` | 6 |
| Off-thread `BlockJob` callback snapshot for `ReflowDocument` attributes | `jam/jam_gui_basics/widgets/jam_TextEditor.cpp:2085-2189` | `TextEditor::BlockJob`, `LiveJob::runJob`, `HistoryJob::runJob` | 9 |
| `AttributedString::ColourEntry` with `isColourId = 1` resolved at paint | `jam/jam_core/text/jam_AttributedString.h:63-69`, `jam_TextBlock.cpp:245-270` | `AttributedString::addColourId`, `ShapedText::getDrawRuns`, `TerminalEncoder::getColour` | 9 |
| CSS section to `ConfigDocument` `theme.md` table round-trip | `jam/jam_web/css/jam_Css.cpp:655-665,2204-2222`, `jam_ConfigDocument.cpp:564-616,1000-1041` | `.window` <-> `## window`, `.metrics` <-> `## metrics`, `.appearance` <-> `## colours` | 2 |
| Per-app user cache directory ownership | `jam/jam_finder/finder/jam_FinderIndex.cpp:5-10` | `jam::File::getUserCacheDirectory (cacheName)` for `index` and `history` folders | 4, 6 |
| `StreamingSocket` clean thread teardown (`shutdown`, `stopThread`, `close`) | `jam/jam_core/network/jam_StreamingSocket.h:48-57` | Loopback socket listener and client thread lifecycle | 8 |
| ENAX host plugin unpack and registration | `end/Source/plugins/Nexus.cpp:98-100,160-188` | `Nexus::registerEVE` (`Id::nexusRegisterEVE`) | 5 |

### 3. Names

| Family | Members | Intent | Step |
|---|---|---|---|
| Product and ENAX plugin classes | `EmptyProcessor`, `EmptyTerminalProcessor`, `EmptyView`, `Nexus::registerEmpty` (`eve/Source/EVEProcessor.h:9`, `EVETerminalProcessor.h:40`, `EVEView.h:21`, `end/Source/plugins/Nexus.h:202`) | PascalCase C++ types matching lowercase product `empty` | 5 |
| Shell integration family | `ShellIntegration`, `ShellPrompt`, `ShellServer` (`eve/Source/ShellIntegration.h:12`) | `Shell*` nouns for shell environment, prompt formatting, and loopback IPC | 5, 7, 8 |
| Document attribute materialisation | `TextEditor::setDocumentAttributes`, `ListingAttributes::setAttributes` (`jam/jam_gui_basics/widgets/jam_TextEditor.h:352`) | Output-domain noun (`NAMES.md` Rule 7); `set*` writes onto target (`Rule 1`) | 9 |
| `Finder*` module types | `FinderIndex`, `FinderComponent`, `FinderFrecency` (`jam/jam_finder/finder/jam_FinderIndex.h:64`, `jam_FinderComponent.h:53`) | `jam_finder` nouns owning indexing, UI, and frecency ranking | 4 |
| `num*` quantity vocabulary | `numCommands`, `numFinderRequests`, `numGridEvents`, `numPrompts`, `numOutputCommands`, `numAhead`, `numBehind`, `numStaged`, `numModified`, `numUntracked`, `numConflicted` (`eve/cast/identifiers.md:16-20`, `jam/cast/finder.md:42`) | Prefix `num*` for counts; never `*Count` (`NAMES.md` Rule 5) | 1, 3, 6 |
| `StyleSheet` icon and colour getters | `getIcon`, `getFileIconId`, `getFileIconColourId`, `fileIconFolderColourId`..`fileIconExecutableColourId`, `promptFrameColourId`..`promptTransientColourId` (`jam/jam_gui_basics/lookandfeel/jam_StyleSheet.h:384,727-730`, `jam/cast/style.md:313-802`) | `get*` pure lookups and `*ColourId` appearance lexicon entries | 2 |
| Terminal wire markers and operations | `ImageEnvelope::em`, `ImageFunction::em`, `map::EmOperation`, `emMarker`, `emOperations`, `emConstruction` (`jam/cast/terminal.md:900,1063,1118`, `jam_TerminalProcessor.h:209,319`) | Lowercase `em` protocol envelope replacing `EVE` | 1 |

### 4. Synthesis

| Rule | Established form | Exemplar |
|---|---|---|
| "String ownership boundary (JAM projects)" | Use `jam::String`, `jam::Strings`, and `std::string_view` everywhere; zero `std::string` or `juce::String` | `eve/Source/EVEView.cpp:18-28,417-428` |
| "No `==` / `!=` on strings" | Dispatch via `Function::Map`, `HashMap`, `Bimap`, or `jam::Identifier` pointer equality; otherwise `.compare (...) == 0` | `jam/jam_terminal/processor/jam_TerminalProcessor.cpp:1288-1317` |
| "Uniform signature in the type" | Declare fixed signature in `jam::Function::Map<jam::Identifier, Capacity, void (jam::Properties&)>` | `end/Source/config/ConfigModel.h:63` |
| "`apply` takes a callable; a write is `set`" | `applyCommands (callback)` invokes callable; `setGridEvents()` and `setAttributes (doc)` write onto target | `eve/Source/EVETerminalProcessor.h:115,130` |
| "No fake-carrier structs" | Build `GitDocument` AST or concrete capability objects (`ShellPrompt`, `ListingAttributes`); zero data-transfer structs | `jam/jam_git/document/jam_GitDocument.h:12-61` |
| "No Includes in Submodule Headers or Source Files" | Submodule `.h` and `.cpp` hold zero `#include` lines; topmost `jam_<module>.h` aggregates all includes | `jam/jam_terminal/jam_terminal.h:37-60`, `jam_git/jam_git.h:28-32` |
| "One object, one translation unit" | Declarations, templates, and `constexpr` stay in `.h`; all non-template bodies live in the matching `.cpp` | `jam/jam_terminal/buffers/jam_TerminalEncoder.h:26` |
| "Deadline threads" | `VirtualDevice` clock thread performs zero allocations, locks, filesystem I/O, or `Properties` mutations | `eve/Source/EVETerminalProcessor.cpp:190-243`, `eve/SPEC.md:1292` |

### 5. Extend / Extract

| Need | Owner Module | Existing Abstraction | Proposed Extension / Extraction | Step |
|---|---|---|---|---|
| `OSC 1337;em;` seam, `TERM_PROGRAM=empty`, `OSC 133` block ordering, and SGR writer | `jam_terminal` | `TerminalProcessor`, `TerminalTTY`, `TerminalEncoder` (`jam/jam_terminal/processor/jam_TerminalProcessor.h:209,319`, `jam_TerminalTTY.h:67`, `jam_TerminalEncoder.h:26`) | Rename `EVE` envelope to `em` (`Chars::lowerE`), set `programName` to `"empty"`, emit `Id::outputBlock` before `Id::foregroundProcess` on `OSC 133 C`, emit `Id::exitStatus` on `OSC 133 D`, and expose `TerminalEncoder::writeSgr` | 1 |
| Single `theme.md` / `style.css` SSOT for icons and file/prompt `ColourId`s | `jam_style`, `jam_web`, `jam_markdown`, `jam_gui_basics`, `jam_terminal` | `map::IconId`, `map::ColourId`, `map::FileIconColour`, `CssDocument`, `ConfigDocument`, `CssWriter`, `ConfigValidator`, `StyleSheet`, `StyleTerminal` (`jam/cast/style.md:300,875,1042`, `jam_Css.cpp:655`, `jam_ConfigDocument.cpp:564,1000`, `jam_StyleSheet.cpp:514,761,774`, `jam_StyleTerminal.cpp:119`) | Add `fileIcon*ColourId` (seeded in `StyleSheet`) and `prompt*ColourId` (seeded in `StyleTerminal`), add `.icons` <-> `## icons` round-trip and validation, and extend `StyleSheet::getIcon` and `getFileIconId` for theme overrides and named folders | 2 |
| Hierarchical `.gitignore`, `.git/info/exclude`, and global exclude evaluation in JAM | `jam_git` | `IgnoreRules` in `saw` (`saw/Source/IgnoreRules.h:9-60`) | Extract `IgnoreRules` into `jam::IgnoreRules` (`jam/jam_git/ignore/jam_IgnoreRules.{h,cpp}`) with zero submodule includes | 3 |
| In-process Git `HEAD`, branch, merge-state, ahead/behind, staged, modified, and untracked status | `jam_git` | `jam::GitDocument` (`jam/jam_git/document/jam_GitDocument.h:12-61`) | Extend `GitDocument` with `GitDocument::parseStatus (const File& directory)` over `.git/HEAD`, refs, `.git/index`, objects, and `jam::IgnoreRules` | 3 |
| Persistent time-decayed directory frecency (`z`) and zero-spawn `FinderComponent` list (`zi`) | `jam_finder` | `jam::FinderIndex`, `jam::FinderComponent` (`jam/jam_finder/finder/jam_FinderIndex.h:64-234`, `jam_FinderComponent.cpp:40-44`, `jam/cast/finder.md:90-110`) | Add `jam::FinderFrecency`, `FinderRequest::frecency`, and `FinderIndex::setLines`, and guard `FinderComponent` constructor so `Id::frecency` skips `setSource` and `setRoot` | 4 |

### 6. Absence

| Need | Query | Result | Nearest type | Why no extension |
|---|---|---|---|---|
| Config-driven prompt formatter (`PS1`, line-1 right align, transient prompt) | `saw_read` `["find", "-r", "-i", "ShellPrompt", "-n", "docs/xml/index.xml"]` in `D:/Poems/dev/jam` | `status: "mismatch"` (0 matches) | `jam::TerminalEncoder` (`jam/jam_terminal/buffers/jam_TerminalEncoder.h:26`) | `jam_terminal` (`jam_terminal.h:9`) depends only on `jam_core jam_events jam_data_structures`; importing `StyleSheet`, `ConfigDocument`, and `GitDocument` breaks `MANIFESTO.md` E: *"Layer topology is strictly unidirectional. Lower layers never know about higher layers."* |
| Loopback TCP server answering shell `prompt` and `z` requests outside PTY stdio | `saw_read` `["find", "-r", "-i", "(ShellServer|frecency|zoxide)", "-n", "docs/xml/index.xml"]` in `D:/Poems/dev/jam` | `status: "mismatch"` (0 matches) | `jam::StdioServer` (`jam/jam_terminal/display/jam_StdioServer.h:21`) | `StdioServer` binds process `STDIN`/`STDOUT` rings (`jam_StdioServer.h:16-19`), and `jam_terminal` cannot depend on `jam_finder`, `jam_git`, or `jam_gui_basics` (`MANIFESTO.md` E unidirectional layer topology). |
| `ls` output-block enrichment callback for `TextEditor::setDocumentAttributes` | `saw_read` `["find", "-r", "-i", "(LsEnrich|ListingAttributes)", "-n", "docs/xml/index.xml"]` in `D:/Poems/dev/jam` | `status: "mismatch"` (0 matches) | `jam::ReflowDocument` (`jam/jam_document/document/jam_ReflowDocument.h:35`) and `jam::TextEditor` (`jam/jam_gui_basics/widgets/jam_TextEditor.h:352`) | `eve/SPEC.md:94,1019` forbids `ls` rules inside `ReflowDocument` and `TextEditor` (*"must be SSOT, UNIVERSAL, GENERAL, not hardcoded to specific pattern"*; *"no hardcode about ls nor eza"*). |

## Validation Gate
CONDUCTOR validates each step against `MANIFESTO.md`, `NAMES.md`, `CODING.md`, and locked PLAN decisions. `@Auditor` runs once after ARCHITECT's runtime report, or after the final code step under `no gate`.

## Steps

### Step 1: Update JAM Terminal Seam to `em` and `empty`
**Scope:** `D:/Poems/dev/jam/cast/terminal.md`, `D:/Poems/dev/jam/cast/spell.md`, `D:/Poems/dev/jam/jam_terminal/tty/jam_TerminalTTY.h`, `D:/Poems/dev/jam/jam_terminal/processor/jam_TerminalProcessor.{h,cpp}`, `D:/Poems/dev/jam/jam_terminal/buffers/jam_TerminalEncoder.{h,cpp}`, `D:/Poems/dev/scout/Source/HELP.md`
**Action:**
1. Replace `ImageEnvelope::eve` (`Chars::upperE`) with `em` (`Chars::lowerE`) in `jam/cast/terminal.md:900`.
2. Rename `ImageFunction::eve` to `em` (`jam/cast/terminal.md:1063`).
3. Rename `## EveOperation` to `## EmOperation` in `jam/cast/terminal.md:1118-1135` and `jam/cast/spell.md:2781-2786`.
4. Add `exitStatus` to `jam/cast/terminal.md` `## identifiers`.
5. Set `TerminalTTY::programName` to `"empty"` in `jam_TerminalTTY.h:67`.
6. Rename `eveMarker` to `emMarker { "em;" }`, `eveOperations` to `emOperations`, and `eveConstruction` to `emConstruction` in `jam_TerminalProcessor.{h,cpp}`.
7. Update `OSC 133 C` in `jam_TerminalProcessor.cpp:1363` to emit `Id::outputBlock` before `Id::foregroundProcess`.
8. Update `OSC 133 D` in `jam_TerminalProcessor.cpp:1379-1394` to parse `;exitCode` and emit `Id::exitStatus`.
9. Expose `TerminalEncoder::writeSgr` in `jam_TerminalEncoder.{h,cpp}` and call it from `writeStyle`.
10. Update `EVE` example prose in `scout/Source/HELP.md:168,244,276,278` to `empty`.
**Inventory:** Layer 1 `TerminalProcessor`, `TerminalTTY`, `TerminalEncoder`; Layer 3 `ImageEnvelope::em`, `EmOperation`, `emMarker`; Layer 4 `No == / != on strings`, `One object, one translation unit`; Layer 5 `jam_terminal` row.
**Validation:**
1. Confirm `Chars::lowerE` has zero collision in `map::imageEnvelopeFunctions` (`jam/cast/terminal.md:1437-1457`).
2. Confirm zero `EVE;`, `EveOperation`, or `programName { "EVE" }` tokens remain in `jam/jam_terminal/` and `jam/cast/`.
3. Confirm `MANIFESTO.md`, `CODING.md`, and `NAMES.md` compliance across all modified JAM files.

### Step 2: Extend JAM Theme SSOT for Icons and Colours
**Scope:** `D:/Poems/dev/jam/cast/style.md`, `D:/Poems/dev/jam/jam_web/css/jam_Css.cpp`, `D:/Poems/dev/jam/jam_markdown/document/{jam_ConfigDocument,jam_ConfigValidator,jam_CssWriter}.{h,cpp}`, `D:/Poems/dev/jam/jam_gui_basics/lookandfeel/jam_StyleSheet.{h,cpp}`, `D:/Poems/dev/jam/jam_terminal/style/jam_StyleTerminal.cpp`
**Action:**
1. Add `icons` identifier and prompt/file `IconId` entries (`home`, `root`, `gitBranch`, `promptTransient`, `fileSymlink`, `fileExecutable`, `folderConfig`, `folderGit`) to `jam/cast/style.md`.
2. Add semantic `fileIcon*ColourId` and `prompt*ColourId` entries to `jam/cast/style.md` `## ColourId`.
3. Map each `map::IconId` in `jam/cast/style.md:1042-1083` `## FileIconColour` to its semantic `fileIcon*ColourId`.
4. Seed `fileIcon*ColourId` fallback colours in `StyleSheet` (`jam_StyleSheet.cpp`) so non-terminal GUIs keep valid defaults.
5. Seed `prompt*ColourId` fallback colours in `StyleTerminal::registerStyle` (`jam_StyleTerminal.cpp:119`).
6. Add `.icons` section parsing in `CssDocument` (`jam_Css.cpp:195,655,2216`) symmetrical with `.window`.
7. Add `## icons` <-> `.icons` conversion and validation in `ConfigDocument`, `CssWriter`, and `ConfigValidator`, sharing section helpers with `window`.
8. Extend `StyleSheet::getIcon` and `StyleSheet::getFileIconId` (`jam_StyleSheet.{h,cpp}`) to check `ICONS` overrides and named folders before `folder` or `map::fileExtensionIcon`.
**Inventory:** Layer 1 `CssDocument`, `ConfigDocument`, `ConfigValidator`, `CssWriter`, `StyleSheet`; Layer 2 CSS <-> `theme.md` round-trip; Layer 3 `StyleSheet` getters; Layer 5 `jam_style` / `jam_gui_basics` row.
**Validation:**
1. Confirm `ConfigDocument::toDocument` and `CssWriter::getText` round-trip `.icons` and `## icons` losslessly.
2. Confirm `DirectoryListComponent`, `FileTreeComponent`, `ShellPrompt`, and `ListingAttributes` share `StyleSheet` icon and colour getters (`MANIFESTO.md` S).
3. Confirm `window` and `icons` share one table helper (`CODING.md` DRY).

### Step 3: Extract `jam::IgnoreRules` and Add `jam::GitDocument::parseStatus`
**Scope:** `D:/Poems/dev/jam/cast/core.md`, `D:/Poems/dev/jam/jam_git/jam_git.{h,cpp}`, `D:/Poems/dev/jam/jam_git/ignore/jam_IgnoreRules.{h,cpp}`, `D:/Poems/dev/jam/jam_git/document/jam_GitDocument.{h,cpp}`
**Action:**
1. Add missing Git status identifiers (`branch`, `head`, `numAhead`, `numBehind`, `numStaged`, `numModified`, `numUntracked`, `numConflicted`, `gitState`) to `jam/cast/core.md`.
2. Extract `IgnoreRules` from `saw/Source/IgnoreRules.{h,cpp}` into `jam::IgnoreRules` at `jam/jam_git/ignore/jam_IgnoreRules.{h,cpp}` with zero submodule `#include` lines.
3. Add `jam_IgnoreRules.{h,cpp}` includes to `jam/jam_git/jam_git.{h,cpp}`.
4. Declare `static std::unique_ptr<GitDocument> parseStatus (const File& directory)` on `jam::GitDocument`.
5. Locate the worktree, `gitDirectory`, and `commonDirectory` inside `parseStatus`.
6. Read `HEAD` and state sentinel files (`MERGE_HEAD`, `REBASE_MERGE`, `CHERRY_PICK_HEAD`) in-process.
7. Walk loose and packed commits between `HEAD` and upstream ref with a bounded cap to set `numAhead` and `numBehind`.
8. Compare `HEAD` tree OIDs against `.git/index` entries to count `numStaged` and `numConflicted`.
9. Compare `.git/index` stat fields (hashing blob bytes on stat mismatch) against worktree files to count `numModified`.
10. Scan non-ignored worktree files with `jam::IgnoreRules` to count `numUntracked` and attach per-entry child statuses.
**Inventory:** Layer 1 `GitDocument`, `GitValidator`; Layer 3 `num*` quantities; Layer 4 `No fake-carrier structs`, `No Includes in Submodule Headers`; Layer 5 `jam_git` rows.
**Validation:**
1. Confirm `parseStatus` spawns zero child processes.
2. Confirm all status fields live on `GitDocument` with zero fake-carrier structs (`MANIFESTO.md` E).
3. Confirm `jam_IgnoreRules.{h,cpp}` has zero `#include` lines and uses `not`/`and`/`or` and `.at()`.

### Step 4: Add `jam::FinderFrecency` and `FinderIndex::setLines`
**Scope:** `D:/Poems/dev/jam/cast/finder.md`, `D:/Poems/dev/jam/jam_finder/jam_finder.{h,cpp}`, `D:/Poems/dev/jam/jam_finder/finder/jam_FinderFrecency.{h,cpp}`, `D:/Poems/dev/jam/jam_finder/finder/jam_FinderIndex.{h,cpp}`, `D:/Poems/dev/jam/jam_finder/finder/jam_FinderComponent.cpp`
**Action:**
1. Add `frecency` identifier and `FinderRequest::frecency` (`key = 10`, `value = frecency`) to `jam/cast/finder.md`.
2. Create `jam::FinderFrecency` (`jam/jam_finder/finder/jam_FinderFrecency.{h,cpp}`) persisted to `frecency.tsv` under `File::getUserCacheDirectory (cacheName)` via `TemporaryFile`.
3. Implement `addDirectory`, `removeDirectory`, `findDirectory`, and `getDirectories` on `FinderFrecency` guarded by `ReadWriteLock`.
4. Apply time-decay multipliers (`*4` <=1h, `*2` <=1d, `/2` >1w, `/4` >1mo) and age total rank above `10000.0`.
5. Match ordered keywords with last-segment anchoring and prune deleted directories on match.
6. Add `FinderIndex::setLines (const Strings& lines, const File& directory, std::string_view schemeWord)` to publish an in-memory `ListDocuments` snapshot without spawning a process.
7. Update `FinderIndex::isSourced` (`jam_FinderIndex.cpp:413`) to return true when `Id::source` is non-empty or `Id::frecency` is enabled.
8. Update `FinderComponent::FinderComponent` (`jam_FinderComponent.cpp:40-43`) so `Id::frecency` skips both `index.setSource` and `setRoot`, preserving the preloaded `setLines` snapshot.
**Inventory:** Layer 1 `TemporaryFile`, `Fuzzy::Finder`, `FinderIndex`, `FinderComponent`; Layer 2 cache directory ownership; Layer 3 `Finder*` types; Layer 5 `jam_finder` row.
**Validation:**
1. Confirm `jam_FinderFrecency.{h,cpp}` contains zero `#include` lines and one object per translation unit.
2. Confirm `FinderComponent` opens `Id::frecency` lists with zero `ChildProcess` spawns and does not overwrite `setLines`.
3. Confirm `ReadWriteLock` protects concurrent `addDirectory` writes and `findDirectory` reads.

### Step 5: Rename `EVE` to `empty` (`empt` FourCC) and Update `end` Seam
**Scope:** `D:/Poems/dev/eve/project-info.md`, `D:/Poems/dev/eve/cygwinPTY/project-info.md`, `D:/Poems/dev/eve/cygwinPtyBundle.cmake`, `D:/Poems/dev/eve/cast/{spell.md,files.md,identifiers.md,signing.md}`, `D:/Poems/dev/eve/Source/{EmptyProcessor,EmptyTerminalProcessor,EmptyView,ShellIntegration}.{h,cpp}`, `D:/Poems/dev/eve/Source/layout/{default-empty.md,parameters.md}`, `D:/Poems/dev/end/{project-info.md,cast/identifiers.md,Source/plugins/Nexus.{h,cpp}}`
**Action:**
1. Delete `Source/EVEProcessor.{h,cpp}`, `Source/EVETerminalProcessor.{h,cpp}`, `Source/EVEView.{h,cpp}`, `Source/layout/default-eve.md`, and `EVE.rc` first (`CAROL.md` Refactor-Rewrite Discipline).
2. Create `Source/EmptyProcessor.{h,cpp}`, `Source/EmptyTerminalProcessor.{h,cpp}`, `Source/EmptyView.{h,cpp}`, `Source/layout/default-empty.md`, and `empty.rc` with PascalCase `Empty*` classes.
3. Update `project-info.md` to `@productName = empty`, `com.jreng.empty`, `pluginCode = 0x656d7074u`, `subtype = empt`, `@vst3ClassId = ABCDEF019182FAEB4A524E47656D7074`, `EMPTY_USING_REPLAY=1`, and `@module-path | jam_git | jam_core`.
4. Update `cygwinPTY/project-info.md` to `@productName | empty-cygwinPTY` and reference `../empty.rc` in `cygwinPtyBundle.cmake` and `cast/spell.md`.
5. Update `cast/files.md` (`default-empty.md`, `empty/display.md`, `shellCommand | em`) and `cast/identifiers.md` (`cacheName | empty`).
6. Rename `EVE_*` environment keys and `eve-integration` folder to `EMPTY_*` and `empty-integration` in `Source/ShellIntegration.{h,cpp}`.
7. Rename `nexusRegisterEVE` and `Nexus::registerEVE` to `nexusRegisterEmpty` and `Nexus::registerEmpty` in `D:/Poems/dev/end/`.
8. Keep `end/project-info.md:104` at `../eve/cast/spell.md` until ARCHITECT renames the root folder `D:/Poems/dev/eve` to `D:/Poems/dev/empty`.
**Inventory:** Layer 1 `AudioModel`, `PluginEditorLayout`; Layer 2 ENAX registration; Layer 3 `EmptyProcessor`, `EmptyTerminalProcessor`, `EmptyView`, `Nexus::registerEmpty`.
**Validation:**
1. Confirm deleted `EVE*` files never coexist with `Empty*` files.
2. Confirm FourCC `0x656d7074u` (`empt`) and VST3 ID `ABCDEF019182FAEB4A524E47656D7074` match locked rulings `Q1=C` and `Q4=B`.
3. Confirm all identifiers, macros, and paths use lowercase `empty` and PascalCase `Empty*`.

### Step 6: Wire Command Block Lane, Frecency, and Git Watcher
**Scope:** `D:/Poems/dev/eve/cast/identifiers.md`, `D:/Poems/dev/eve/Source/layout/parameters.md`, `D:/Poems/dev/eve/Source/EmptyTerminalProcessor.{h,cpp}`
**Action:**
1. Add `numOutputCommands`, `outputBlocks`, `commandDurationMs`, `emptyPort`, and `emptyToken` to `cast/identifiers.md`.
2. Add runtime model rows `numOutputCommands`, `exitStatus`, and `commandDurationMs` to `Source/layout/parameters.md` `## model`.
3. Add an `outputCommands` `ByteFIFO` lane on `EmptyTerminalProcessor` and size it in `audioDeviceAboutToStart`.
4. Extract the unpiped command basename on `OSC 133 C`, handling `command ls` and `/bin/ls` while excluding pipelines or redirects.
5. Write `(outputBlock, basename)` to `outputCommands` and increment `Id::numOutputCommands`.
6. On `OSC 133 D` (`Id::exitStatus`), store `Id::exitStatus` and elapsed `Id::commandDurationMs` on `terminalModel`.
7. Add `EmptyTerminalProcessor::setOutputCommands()` to drain `outputCommands` onto `terminalModel` `outputBlocks` on the message thread and prune blocks before `firstLine`.
8. Own `jam::FinderFrecency` and coalesced `jam::FileWatcher` on `EmptyTerminalProcessor`.
9. On message-thread `Id::cwd` updates (`OSC 7`), call `frecency.addDirectory`, watch `.git` and `cwd`, and publish an immutable `std::shared_ptr<const jam::GitDocument>` snapshot off-thread.
**Inventory:** Layer 1 `ByteFIFO`, `FileWatcher`, `Model`, `GitDocument`; Layer 2 `ByteFIFO` lane + message-thread drain, `FileWatcher`; Layer 3 `numOutputCommands`; Layer 4 `Deadline threads`.
**Validation:**
1. Confirm `EmptyTerminalProcessor::process()` performs zero allocations, locks, or disk I/O (`MANIFESTO.md` B, D; `SPEC.md:1292`).
2. Confirm a single-tick `ls` command records `(outputBlock, "ls")` in `outputBlocks` while `ls | cat` is excluded.
3. Confirm `OSC 7` updates `FinderFrecency` with zero `zoxide` or `cygpath` spawns.

### Step 7: Implement `ShellPrompt`, Prompt Validation, and Theme Defaults
**Scope:** `D:/Poems/dev/eve/Source/layout/default-empty.md`, `D:/Poems/dev/eve/Source/layout/style.css`, `D:/Poems/dev/eve/Source/ShellPrompt.{h,cpp}`, `D:/Poems/dev/eve/Source/EmptyProcessor.{h,cpp}`, `D:/Poems/dev/eve/project-info.md`
**Action:**
1. Add `prompt`, `transient prompt`, `prompt path` (`folder, short, full`), `prompt duration`, `ls icons`, and `ls git` rows to `## display` in `Source/layout/default-empty.md`.
2. Add child-form `## prompt` table (`key | type | value | line | align | colour | description`) to `Source/layout/default-empty.md` seeded with ARCHITECT's `gfx` segments (`frame top`, `root`, `path`, `status`, `duration`, `git`, `frame bottom`, `transient`).
3. Register `## prompt` validation rules (`line` range `0..2`, `align` choices `left`/`right`, and valid `ColourId` names) on `EmptyProcessor`'s `PluginEditorLayout` `rules` (`SPEC.md:1262`).
4. Add `.icons`, `--FileIcon--*ColourId`, and `--Prompt--*ColourId` entries to `Source/layout/style.css` using `:root` palette variables (`mediterranea`, `paradiso`, `paleSky`, `silkStar`, `blueBikini`, `preciousPersimmon`, `mattWhite`).
5. Create immutable capability class `ShellPrompt` (`Source/ShellPrompt.{h,cpp}`, registered in `project-info.md`) built from `StyleSheet` on the message thread.
6. Publish `std::shared_ptr<const ShellPrompt>` from `EmptyProcessor` at startup and on every `StyleManager` reload so `ShellPrompt` works when `EmptyView` is closed.
7. Implement `ShellPrompt::getPrompt` and `getTransientPrompt` using `Function::Map` segment dispatch and UAX #11 right-alignment.
8. Encode segment colours via `TerminalEncoder::writeSgr` and wrap non-printing escapes for `zsh` (`%{...%}`), `bash` (`\x01...\x02`), or `pwsh`.
**Inventory:** Layer 1 `ConfigDocument`, `ConfigValidator`, `PluginEditorLayout`, `StyleSheet`, `TerminalEncoder`, `GitDocument`; Layer 3 `ShellPrompt`, `prompt*ColourId`; Layer 4 `No fake-carrier structs`, `No == / != on strings`; Layer 6 `ShellPrompt` row.
**Validation:**
1. Confirm `ConfigValidator` validates `default-empty.md`, `## prompt`, and generated `theme.md` cleanly and routes malformed user edits to `messageOverlay`.
2. Confirm `ShellPrompt` is immutable after creation (`MANIFESTO.md` E) and uses `Function::Map` with 3 branches or fewer (`MANIFESTO.md` L).
3. Confirm `ShellPrompt` operates safely off-thread without `EmptyView`.

### Step 8: Implement Loopback `ShellServer` and `em` / `z` / `zi` Hooks
**Scope:** `D:/Poems/dev/eve/Source/ShellServer.{h,cpp}`, `D:/Poems/dev/eve/Source/ShellIntegration.{h,cpp}`, `D:/Poems/dev/eve/Source/EmptyTerminalProcessor.{h,cpp}`, `D:/Poems/dev/eve/Source/shell/{em,zsh_zshenv.zsh,zsh_integration.zsh,bash_integration.bash,powershell_integration.ps1}`, `D:/Poems/dev/eve/project-info.md`
**Action:**
1. Delete `Source/shell/eve` first, and create `Source/shell/em`.
2. Create `ShellServer` (`Source/ShellServer.{h,cpp}`, registered in `project-info.md`) owning a `jam::StreamingSocket` bound to `127.0.0.1:0`, a session `jam::UUID` token, and a `jam::Thread`.
3. Read only the published `std::shared_ptr<const ShellPrompt>`, `std::shared_ptr<const GitDocument>`, and `FinderFrecency` inside `ShellServer` to answer token-authenticated `prompt`, `transient`, and `z` requests.
4. Stop `ShellServer` in `~ShellServer()` via `shutdown()`, `stopThread()`, and `close()` (`jam_StreamingSocket.h:51-55`).
5. Export `EMPTY_PORT` and `EMPTY_TOKEN` in `ShellIntegration::getShellEnvironment`.
6. Implement `_em_encode`, pure-shell `_em_cwd` (zero `cygpath`), and `em` (`OSC 1337;em;`) in `Source/shell/em`.
7. Implement `z` (`-`, `$HOME`, existing folder, or socket query + `builtin cd`) and `zi` (`em finder frecency=1 scheme=history` + `builtin cd`) in `Source/shell/em`.
8. Update `zsh_zshenv.zsh`, `zsh_integration.zsh` (`zsh/net/tcp` `ztcp` persistent fd, `_em_precmd`, `TRAPWINCH`, `zle-line-finish` transient prompt), `bash_integration.bash` (`/dev/tcp`), and `powershell_integration.ps1` (`TcpClient`).
**Inventory:** Layer 1 `StreamingSocket`; Layer 2 `StreamingSocket` teardown; Layer 3 `ShellServer`; Layer 6 `ShellServer` row.
**Validation:**
1. Confirm zero Win32 child spawns and zero ConPTY activations occur during `zsh` startup, `precmd`, `zle-line-finish`, `cd`, and `z` (`RFC-msys2-native-prompt-conpty-echo.md`).
2. Confirm `ShellServer` never writes to PTY stdin (`addInput`).
3. Confirm `nvim.exe` and `claude.exe` retain ConPTY support because `MSYS=disable_pcon` is never set.

### Step 9: Implement GUI `ls` Materialisation (`ListingAttributes`) and `zi` Wiring
**Scope:** `D:/Poems/dev/eve/Source/ListingAttributes.{h,cpp}`, `D:/Poems/dev/eve/Source/EmptyView.{h,cpp}`, `D:/Poems/dev/eve/project-info.md`
**Action:**
1. Create immutable capability class `ListingAttributes` (`Source/ListingAttributes.{h,cpp}`, registered in `project-info.md`).
2. Snapshot `ls` `outputBlock` IDs, `ls` toggles, `StyleSheet` icons and `ColourId`s, and `GitDocument` statuses on the message thread.
3. Implement `ListingAttributes::setAttributes (jam::ReflowDocument& document) const` for `TextEditor::setDocumentAttributes`.
4. Skip lines outside `ls` `outputBlock`s or when `ls icons` is `false`.
5. For grid lines (`ReflowDocument::isGridLine`), inspect each entry's `file://` `AttributedString::Link` and prepend themed icon and Git glyphs with `addColourId` (`isColourId = 1`).
6. Colour grid entry names by `ColourId`, update token spans, and preserve `flexGap` order atoms and `Link` runs.
7. For non-grid `ls` lines (`ls -1`, `ls -la`), prepend the themed icon and Git glyph before the linked filename span.
8. Tint non-grid metadata and filename runs by `ColourId` and keep the `Link` run aligned.
9. Bind `editor.setDocumentAttributes` in `EmptyView::initialiseView()` and refresh the snapshot on `outputBlocks`, Git, or `styleSheetChanged()` updates.
10. Re-materialise resident `TextEditor` blocks whenever `styleSheetChanged()` fires.
11. Handle `Id::numOutputCommands` in `EmptyView::registerTerminalEvents` via `terminalProcessor.setOutputCommands()`.
12. Populate `finderIndex.setLines` when `Id::frecency` is set in `EmptyView::addFinder`.
13. Return the chosen folder to `zi` via `TerminalProcessor::setFinderReport` (`jam_TerminalProcessor.cpp:1429`).
**Inventory:** Layer 1 `AttributedString`, `ReflowDocument`, `StyleSheet`, `TextEditor::setDocumentAttributes`, `TextBlock::setGridRows`, `TerminalProcessor`, `FinderComponent`; Layer 2 `BlockJob` snapshot, `ColourEntry`; Layer 3 `ListingAttributes::setAttributes`; Layer 6 `ListingAttributes` row.
**Validation:**
1. Confirm `jam::Swap` bytes stay untouched and `TextEditor` / `ReflowDocument` remain 100% `ls`-free (`SPEC.md:94,921,1019`).
2. Confirm window resize reflows enriched `ls` grids via `TextBlock::setGridRows` and `open` mode (`prefix + o`) hint labels align with filenames.
3. Confirm `empty/theme.md` edits hot-reload `ls` blocks, `FinderComponent`, and the next prompt together, and `zi` `cd`s into the selected folder.

### Step 10: Clean Up User Shell Dotfiles (`zshrc` and `fzf-end.sh`)
**Scope:** `C:/Users/jreng/.config/zsh/zshrc`, `C:/Users/jreng/.config/zsh/fzf-end.sh`
**Action:**
1. Remove the `eza` aliases (`zshrc:40-42`), `oh-my-posh` init and `TRAPWINCH` (`zshrc:178-183`), and `zoxide` / `__zoxide_pwd` `cygpath` hooks (`zshrc:185-187`) from `C:/Users/jreng/.config/zsh/zshrc`.
2. Update `C:/Users/jreng/.config/zsh/fzf-end.sh:10-15,28-32` to call `em preview` instead of `eve preview` and `ls -la` without `eza`.
**Inventory:** `RFC-msys2-native-prompt-conpty-echo.md` Targets (`C:/Users/jreng/.config/zsh/zshrc`).
**Validation:**
1. Confirm `zshrc` spawns zero `eza`, `oh-my-posh`, `zoxide`, or `cygpath` processes at startup or `precmd`.
2. Confirm `fzf-end.sh` emits `OSC 1337;em;preview`.

### Step 11: Update `SPEC.md` to `empty` and Native Terminal Architecture
**Scope:** `D:/Poems/dev/eve/SPEC.md`
**Action:**
1. Update `SPEC.md` identity to `empty`, bundle `com.jreng.empty`, FourCC `empt`, `TERM_PROGRAM=empty`, and CLI `em`.
2. Update `SPEC.md` wire marker to `OSC 1337;em;` and config paths to `empty/display.md` and `empty/theme.md`.
3. Document `## icons` in `theme.md`, `## prompt` in `display.md`, loopback `ShellServer` IPC, `OSC 7` `FinderFrecency` (`z` / `zi`), `GitDocument::parseStatus`, and `ListingAttributes` materialisation.
**Inventory:** Project specification sync (`eve/SPEC.md:1-1324`).
**Validation:**
1. Confirm every locked decision (`Q1=C`, `Q2=B`, `Q3=A`, `Q4=B`, `theme.md` SSOT) matches `SPEC.md`.
2. Confirm `SPEC.md` obeys ASD-STE100.

## BLESSED Alignment
- **B — Bound:** Every object has one owner (`EmptyProcessor` owns `StyleManager`; `EmptyTerminalProcessor` owns `FinderFrecency` and `ShellServer`). `ShellServer` shuts down its socket before stopping its thread.
- **L — Lean:** Every dispatch uses `Function::Map`, `HashMap`, `Bimap`, or `std::array` with at most 3 branches. Shared Git, ignore, theme, and frecency primitives live in JAM modules.
- **E — Explicit:** Wire markers (`em;`), FourCC (`0x656d7074u`), and ports (`EMPTY_PORT`, `EMPTY_TOKEN`) use named constants. Code uses `EXPECT`, positive nesting, result returns, and `.at()`.
- **S — Single Source of Truth:** `theme.md` (`## icons`, `## colours`) governs icons and colours across `FinderComponent`, `FileTreeComponent`, `ShellPrompt`, and `ListingAttributes`. `display.md` governs prompt layout and keys, while `Swap` owns terminal history.
- **S — Stateless:** `ShellPrompt` and `ListingAttributes` are immutable after creation and hold zero mutable state. Persistent state lives only in `terminalModel`, `Swap`, and `FinderFrecency`.
- **E — Encapsulation:** Dependencies flow unidirectionally from `jam_core` up to `empty`. `TextEditor` and `ReflowDocument` remain `ls`-free, and zero fake-carrier structs exist.
- **D — Deterministic:** `outputCommands` `ByteFIFO` records every command block without single-tick races. Loopback TCP IPC eliminates ConPTY `transfer_input` echo leaks (`cdcdcd%`) and subshell lag.

## Risks / Open Questions
- None. ARCHITECT locked all four `/ask` decisions (`C`, `B`, `A`, `B`) and the `theme.md` SSOT ruling.
