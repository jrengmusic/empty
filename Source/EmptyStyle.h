/**
 * @file EmptyStyle.h
 * @brief GUI-layer prompt and file-listing materialisation for terminal documents in `empty`.
 */
#pragma once
#include <jam.h>
#include "EmptyTerminalProcessor.h"

/**
 * @struct EmptyStyle
 * @brief Materialises selectable shell prompts and `file://` listing decorations on `jam::TextEditor` documents.
 *
 * Shell prompt tools normally run child processes and write ANSI sequences back through the PTY.
 * On Windows ConPTY, extra prompt round-trips cause input re-echo leaks and process-spawn delay.
 * `EmptyStyle` moves prompt rendering and `ls` enrichment to the message-thread layout pass.
 * That boundary keeps `Swap` history and PTY wire bytes free of UI presentation state.
 *
 * Call `registerStyle()` once per terminal `jam::TextEditor` before binding the terminal getters.
 * Use `EmptyStyle` for `empty` terminal viewports.
 * Use `jam::StyleTerminal` alone when a viewport needs raw shell output without prompt or `file://` decoration.
 *
 * @code{.cpp}
 * EmptyStyle::registerStyle (editor.getStyle(), terminalProcessor);
 * editor.bindToTerminal (terminalProcessor.terminalGetters);
 * @endcode
 *
 * @see jam::StyleTerminal, jam::StyleSheet::registerDocument, EmptyTerminalProcessor
 */
struct EmptyStyle
{
    /**
     * @brief Attaches the prompt and file-listing document callback to @p style.
     *
     * `jam::TextEditor::setLayout()` runs the callback on the message thread for each materialised `jam::Document`.
     * When `prompt` is true in `display.md`, the callback removes continuation prompt rows with `Id::prompt` \< 0.
     * It inserts the configured header row above active prompts, or collapses historical prompts to the transient icon.
     * Rewritten prompt cells update `Id::tokens`, `Id::commandStart`, `Id::offset`, and `Id::prefix` so text stays selectable.
     * When `lsIcons` or `lsGit` is true, the callback decorates `OSC 8` `file://` runs in output blocks.
     * Each file run receives its file icon and `jam::GitDocument` status glyph.
     *
     * @param style              Style sheet that the target `jam::TextEditor` owns.
     * @param terminalProcessor  Terminal processor that supplies prompt snapshots and `jam::GitDocument` state.
     * @pre @p terminalProcessor outlives @p style, because the callback captures a reference to @p terminalProcessor.
     * @see jam::StyleSheet::registerDocument
     */
    static void registerStyle (jam::StyleSheet& style, const EmptyTerminalProcessor& terminalProcessor);
};
