# empty
**Embeddable Viewport Endpoint**

`empty` is the fastest modern terminal emulator built with lock-free audio architecture discipline. "Fastest" is profiled, measured, and compared head to head with modern terminal emulators.

---

## Why

A terminal's content must never be destroyed by SIGWINCH or a window resize. `empty` keeps terminal content intact across every resize and composes with Finder-grade file navigation.

`empty` is a JAM application, not a legacy terminal. Every widget is a `jam::Component`. The terminal is one `jam::Component` at the center of the surface.

---

## Architecture

`empty` uses audio plugin architecture: Model, View, Processor. The Model holds state. The Processor owns terminal emulation on the clock's tick under lock-free audio discipline. View components stay dumb: they paint and own nothing.

The clock tick reads and writes the PTY and decodes VT bytes. The message thread lays out and paints. Lock-free FIFOs join them. The terminal chain starts no thread of its own; the TTY clocks it in the PTY's rhythm. Background workers handle `jam::FinderIndex`, `jam::DocumentLoader`, and `jam::GitDocument::parseStatus`.

Rendering never touches the terminal. Terminal images arrive as bytes to the message thread, where ephemeral `jam::ImagePreviewComponent` widgets draw them.

The specification is [SPEC.md](SPEC.md).

---

## What

### Speed

`seq 1 N` timed by the zsh `time` builtin inside each terminal, same machine. The full method and raw lines are in [comparison.md](comparison.md).

| terminal  | 1M      | 10M     | 100M     |
|-----------|---------|---------|----------|
| empty     | 0.543 s | 5.474 s | 53.668 s |
| WezTerm   | 0.617 s | 6.299 s | 1:00.90  |
| Ghostty   | 0.642 s | 6.421 s | 1:02.08  |
| kitty     | 0.696 s | 6.915 s | 1:06.38  |
| Alacritty | 0.746 s | 7.422 s | 1:11.49  |

### Terminal

- Runs `$SHELL` (else `/bin/zsh`) on macOS and MSYS2 zsh on Windows (`empty-cygwinPTY`). On Windows, when that shell does not open, `empty` tries PowerShell, then `cmd.exe`. The `shell` row of `## settings` sets a different shell. Shell integration supports zsh, bash, PowerShell, and `cmd.exe`: OSC 7 (working folder), OSC 133 A, B, C, D (prompt and command marks; `cmd.exe` emits OSC 7 and OSC 133 A/B via `PROMPT`), and GUI-layer prompt rendering (`EmptyStyle` via `StyleSheet::registerDocument` + in-process `jam::GitDocument::parseStatus` / `jam::IgnoreRules` / `jam::GitConfig`) with zero child process spawns in shell hooks. `empty` also handles OSC 0 and 2 (title), OSC 8 (hyperlink), OSC 11 (background colour query), OSC 52 (clipboard write), DEC 2026 (synchronized output), XTVERSION, and DECRQM. `SPEC.md` has the table.
- History lines live in a record on disk (`jam::Swap`); `history capacity` in `## settings` sets the line cap (10000 by default).
- Reflow belongs to the view: wrapping follows the view's own width, never the PTY window size.
- `EmptyStyle` enriches `ls` output strictly on the existing `file://` URI / `ReflowDocument` lane via `StyleSheet::registerDocument` with themed Nerd Font icons and per-file Git status markers.
- Normal, visual, and open modes provide vim keys over terminal content.

### Shell API

Shell integration adds `em` to `PATH`. It speaks `empty`'s envelope, `ESC ] 1337 ; em ; <operation> ; <args> BEL`:

- `em command <name>` — runs an `empty` command, the same command a key binding runs.
- `em preview <file> [argument]` — shows the image file in the preview box without image bytes crossing the terminal. In an fzf preview command, `em preview {}` fills the preview box; `em preview` with no file clears it.
- `em finder [args]` — opens the FuzzyFinder popup over the filesystem or a piped list and replies with the selected path(s).

### Formats and platforms

Standalone, VST, VST3, and AU on macOS (Intel and Apple silicon) and Windows. END hosts `empty` in every pane.

---

## How

**Requirements:** a C++17 compiler (Xcode clang on macOS, MSVC or clang-cl on Windows), CMake 4.2+, Ninja, ccache, Doxygen, CAST, Vulkan SDK (`../../Vulkan`), and JAM (`../jam`).

```bash
cast cast/spell.md --debug
```

`project-info.md` is the SSOT for build metadata; `CMakeLists.txt` is generated from it.

On first launch, `empty` writes its config to `~/.config/end/empty/display.md` (display toggles, `## prompt` layout, key bindings, settings, and window chrome). `empty` reads its theme from `~/.config/end/empty/theme.md` and writes defaults when that file is missing or older. `Source/layout/style.css` defines the theme tree: `:root` palette, `.appearance` colours and fonts, `.metrics`, `.icons` (`## icons` Nerd Font glyph overrides), `@font-face` fonts, and `.markdown` overrides. Each `.DARK` block holds the dark values of its base block. Valid disk files overlay binary defaults row by row; errors keep defaults and show in `empty`'s overlay.

| Feature | Status |
|---------|--------|
| Image preview in the text (images, GIF animation, ephemeral overlay) | Done |
| Terminal images from iTerm2, Sixel, and Kitty via Preview | Done |
| Column lists from `ls` with icons and Git status on the URI/reflow lane; `ctrl+shift+j` / `ctrl+shift+k` move the column list | Done |
| FuzzyFinder at the prompt: fzf search and Finder browse | Done |
| Native shell prompt (`EmptyStyle` via `StyleSheet::registerDocument`, in-process `jam::GitDocument::parseStatus`) | Done |
| Markdown files open as a full view, rendered as Whelmed renders them | Done |

---

## License

MIT.

---

*conceived with [CAROL](https://github.com/jrengmusic/carol)*

Rock 'n Roll!

**JRENG!**
