/**
 * @file ShellIntegration.h
 * @brief Shell script deployment, environment setup, URI decoding, and directory-switch framing for `empty`.
 */
#pragma once
#include <jam.h>
#include "generated/Generated.h"

/**
 * @class ShellIntegration
 * @brief Static shell-integration boundary deploying hook scripts and formatting shell-specific commands.
 *
 * Supported shells (`zsh`, `bash`, `powershell`, `pwsh`, `cmd`) use distinct startup variables, quotes, and line clears.
 * `ShellIntegration` keeps all shell-specific framing in one stateless lookup class.
 * `EmptyTerminalProcessor`, `EmptyStyle`, and `EmptyView` call this class and stay shell-agnostic.
 *
 * Call `addShellScripts()`, `getShellArguments()`, and `getShellEnvironment()` during PTY launch.
 * Call `isFileUri()` and `getLocalFile()` when decoding `OSC 7` or `OSC 8` paths.
 * Call `appendDirectoryCommand()` when sending silent or typed directory switches.
 *
 * @code{.cpp}
 * ShellIntegration::addShellScripts (scriptDirectory);
 * const auto args { ShellIntegration::getShellArguments (shellProgram, scriptDirectory) };
 * const auto env { ShellIntegration::getShellEnvironment (shellProgram, scriptDirectory) };
 * @endcode
 *
 * @see EmptyTerminalProcessor, EmptyStyle, EmptyView
 */
class ShellIntegration
{
public:
    /**
     * @brief Returns the initial working directory from the `startDirectory` setting.
     *
     * Expands bare `~`, `~/...`, and `~\...` prefixes against `jam::File::getUserHomeDirectory()`.
     * Resolves other relative paths under the user home directory without stripping `~user` prefixes.
     *
     * @return Resolved start directory, defaulting to the user home directory when `startDirectory` is unset.
     */
    static jam::File getStartDirectory();

    /**
     * @brief Writes the bundled shell-integration scripts and `em` CLI script into @p directory.
     *
     * Always creates @p directory.
     * Writes no script files when `isShellIntegrated()` returns `false`.
     * Otherwise writes `.zshenv` and `empty-integration` in `directory/zsh/`, plus `bash`, `PowerShell`, and `em` in @p directory.
     * Marks `em` executable after writing.
     *
     * @param directory  Destination folder for unpacked integration scripts.
     */
    static void addShellScripts (const jam::File& directory);

#if JAM_WINDOWS
    /**
     * @brief Unpacks and returns `empty-cygwinPTY.exe` under a build-hash subdirectory of @p directory.
     *
     * Extracts the helper into `directory/` plus `CAST_CYGWIN_PTY_HASH` through `jam::ZipFile::getOrCreateUncompressed`.
     * Hash subdirectories let Debug and Release builds run together on Windows without locking one shared executable.
     *
     * @param directory  Parent shell-integration folder that holds the build-hash subdirectory.
     * @return           Unpacked helper executable, or an empty `jam::File` when no archive exists or extraction fails.
     * @see jam::ZipFile::getOrCreateUncompressed
     */
    static jam::File getOrCreateCygwinPty (const jam::File& directory);
#endif

    /**
     * @brief Returns the extra environment variables that @p shell receives at PTY launch.
     *
     * Returns an empty map when `isShellIntegrated()` returns `false`.
     * Otherwise sets `CHERE_INVOKING=1` for every shell and adds shell-specific hooks:
     * - `zsh`: sets `ZDOTDIR` to `directory/zsh` and saves any parent `ZDOTDIR` in `EMPTY_ORIG_ZDOTDIR`.
     * - `bash`: sets `ENV` to the bash script, `EMPTY_BASH_INJECT=1`, and `EMPTY_BASH_UNEXPORT_HISTFILE=1`.
     * - `cmd`: sets `PROMPT` so `cmd.exe` emits `OSC 7`, `OSC 133;A`, and `OSC 133;B` around each prompt.
     *
     * @param shell      Shell executable name or path, keyed by file name without extension.
     * @param directory  Directory populated by `addShellScripts()`.
     * @return           Environment key-value pairs merged onto the parent environment.
     */
    static jam::HashMap<jam::String, jam::String> getShellEnvironment (std::string_view shell, const jam::File& directory);

    /**
     * @brief Returns extra command-line arguments that load integration hooks in @p shell.
     *
     * Returns `--posix` for `bash` and dot-sourcing arguments for `powershell` and `pwsh`.
     * Returns an empty string for other shells or when `isShellIntegrated()` returns `false`.
     *
     * @param shell      Shell executable name or path, keyed by file name without extension.
     * @param directory  Directory populated by `addShellScripts()`.
     * @return           Space-separated launch arguments, or an empty string when none apply.
     */
    static jam::String getShellArguments (std::string_view shell, const jam::File& directory);

    /**
     * @brief Appends @p path to @p output using the quoting rules of @p shell.
     *
     * Uses double quotes with `""` escaping for `cmd`.
     * Uses single quotes with `''` escaping for `powershell` and `pwsh`.
     * Uses single quotes with `'\''` escaping for POSIX shells.
     *
     * @param output  Command buffer that receives the quoted path.
     * @param shell   Shell executable name or path, keyed by file name without extension.
     * @param path    Filesystem path to quote.
     */
    static void appendPath (jam::String& output, std::string_view shell, std::string_view path);

    /**
     * @brief Tests whether @p uri starts with the `file://` scheme prefix.
     *
     * Call `isFileUri()` before `getLocalFile()` on `OSC 7` directory URIs or `OSC 8` link targets.
     *
     * @param uri  Candidate URI text.
     * @return     `true` when @p uri starts with `"file://"`; `false` otherwise.
     */
    static bool isFileUri (std::string_view uri) noexcept;

    /**
     * @brief Converts a `file://` URI into a local `jam::File`, preserving raw Windows backslashes from `cmd.exe`.
     *
     * `cmd.exe` `$P` expands drive paths with raw backslashes inside `file:///C:\...`.
     * When @p urlText starts with `file:///` and holds a backslash, constructs `jam::File` directly from the slice.
     * Otherwise delegates host stripping and percent-decoding to `jam::URL::getLocalFile()`.
     *
     * @param urlText  `file://` URI text to decode.
     * @return         Local filesystem path for @p urlText.
     * @pre `isFileUri (urlText)` is `true`.
     */
    static jam::File getLocalFile (std::string_view urlText);

    /**
     * @brief Reports whether @p shell executes @p command silently through an in-shell widget binding.
     *
     * Returns `true` only when `isShellIntegrated()` is `true`, @p command is `cd`, and @p shell is `zsh` or `bash`.
     * Both shells bind `\x1b[2000~` to the `_em_cd` widget in their integration scripts.
     *
     * @param shell    Shell executable name or path, keyed by file name without extension.
     * @param command  Directory-change command word, such as `"cd"`.
     * @return         `true` when `appendDirectoryCommand()` emits the silent escape sequence.
     */
    static bool hasSilentDirectorySwitch (std::string_view shell, std::string_view command);

    /**
     * @brief Appends a silent widget sequence or a quoted directory command line to @p output.
     *
     * When `hasSilentDirectorySwitch (shell, command)` is `true`, appends `\x1b[2000~`, @p path, and BEL (`\a`).
     * `_em_cd` then changes directory in place without adding an entry to shell history.
     * Otherwise appends optional line-clear bytes, @p command (with `/d` on `cmd`), a space, quoted @p path, and `\r`.
     *
     * @param output     Destination byte buffer for the PTY input lane.
     * @param shell      Shell executable name or path, keyed by file name without extension.
     * @param command    Command word to run when silent switching does not apply.
     * @param path       Target directory or file path.
     * @param clearLine  When `true`, prepends `getClearLineBytes (shell)` on the non-silent path.
     * @pre `not hasControlByte (path)` when `hasSilentDirectorySwitch (shell, command)` is `true`.
     */
    static void appendDirectoryCommand (jam::String& output, std::string_view shell, std::string_view command, std::string_view path, bool clearLine);

    /**
     * @brief Returns the keystroke bytes that clear the active input line in @p shell.
     *
     * Returns `\x1b` (`Escape`) for `powershell`, `pwsh`, and `cmd`.
     * Returns `\x05\x15` (`Ctrl+E`, `Ctrl+U`) for POSIX readline and ZLE shells.
     *
     * @param shell  Shell executable name or path, keyed by file name without extension.
     * @return       Static byte sequence that clears partially typed prompt input.
     */
    static std::string_view getClearLineBytes (std::string_view shell);

    /**
     * @brief Reports whether the `shellIntegration` user setting is active.
     *
     * @return `true` when `shellIntegration` resolves to `"true"` in `ParameterManager` settings.
     */
    static bool isShellIntegrated();

    /**
     * @brief Tests whether @p path contains any ASCII control byte (`std::iscntrl`).
     *
     * Rejects paths with BEL, LF, CR, or other control bytes that break escape framing or shell quoting.
     *
     * @param path  UTF-8 path text to test.
     * @return      `true` when any byte in @p path is a control character; `false` otherwise.
     */
    static bool hasControlByte (std::string_view path);

private:
    /**
     * @brief Extracts the extensionless file stem that keys the shell lookup tables.
     *
     * @param shell  Shell executable name or path, such as `"/bin/zsh"` or `"pwsh.exe"`.
     * @return       Extensionless stem, such as `"zsh"` or `"pwsh"`.
     */
    static jam::String getShellKey (std::string_view shell);
};
