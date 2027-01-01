#include "ShellIntegration.h"

static constexpr std::string_view zshDirectory { "zsh" };
static constexpr std::string_view zshShell { "zsh" };
static constexpr std::string_view bashShell { "bash" };
static constexpr std::string_view powershellShell { "powershell" };
static constexpr std::string_view pwshShell { "pwsh" };
static constexpr std::string_view cmdShell { "cmd" };
static constexpr std::string_view powershellEscapedQuote { "''" };
static constexpr std::string_view fileSchemePrefix { "file://" };

bool ShellIntegration::isFileUri (std::string_view uri) noexcept
{
    return uri.size() >= fileSchemePrefix.size() and uri.substr (0, fileSchemePrefix.size()).compare (fileSchemePrefix) == 0;
}

bool ShellIntegration::isShellIntegrated()
{
    const auto text { jam::ParameterManager::getInstance()->getDefaultValueForSettings (jam::String::toTag (Id::shellIntegration), Id::tokenTrue.toStringView()) };

    return jam::Identifier { text } == Id::tokenTrue;
}

jam::File ShellIntegration::getStartDirectory()
{
    static constexpr char homePrefix { '~' };
    static constexpr char forwardSlash { '/' };
    static constexpr char backslash { '\\' };
    static constexpr std::string_view pathSeparators { "/\\" };

    const auto homeDirectory { jam::File::getUserHomeDirectory() };
    const auto startDirectory { jam::ParameterManager::getInstance()->getDefaultValueForSettings (jam::String::toTag (Id::startDirectory), homeDirectory.getFullPathName()) };
    const std::string_view startView { startDirectory };
    const bool isHomeOnly { startView.size() == 1 and startView.front() == homePrefix };
    const bool isHomeChild { startView.size() > 1 and startView.front() == homePrefix and (startView.at (1) == forwardSlash or startView.at (1) == backslash) };

    if (isHomeOnly or isHomeChild)
    {
        const auto trimmed { startView.substr (1) };
        const auto firstNonSep { trimmed.find_first_not_of (pathSeparators) };
        return homeDirectory.getChildFile (firstNonSep == std::string_view::npos ? std::string_view {} : trimmed.substr (firstNonSep));
    }

    return homeDirectory.getChildFile (startDirectory);
}

void ShellIntegration::addShellScripts (const jam::File& directory)
{
    static constexpr std::string_view zshIntegrationFile { "empty-integration" };
    static constexpr std::string_view zshEnvironmentFile { ".zshenv" };

    directory.createDirectory();

    if (isShellIntegrated())
    {
        const auto zshFolder { jam::File::getOrCreateDirectory (directory, zshDirectory) };

        const auto commandFile { directory.getChildFile (files::shellCommand.toString()) };
        const std::array<std::pair<jam::File, jam::Identifier>, 5> scripts { {
            { zshFolder.getChildFile (zshEnvironmentFile), files::zshEnvironment },
            { zshFolder.getChildFile (zshIntegrationFile), files::zshIntegration },
            { directory.getChildFile (files::bashIntegration.toString()), files::bashIntegration },
            { directory.getChildFile (files::powershellIntegration.toString()), files::powershellIntegration },
            { commandFile, files::shellCommand }
        } };

        for (const auto& [script, resourceName] : scripts)
        {
            const BinaryData::Raw resource { resourceName };
            const auto written { script.replaceWithData (jam::Span<const uint8_t> { reinterpret_cast<const uint8_t*> (resource.data), static_cast<size_t> (resource.size) }) };

            if (written.failed())
                jam::Logger::write (script.getFullPathName(), written.getErrorMessage());
        }

        commandFile.setExecutePermission (true);
    }
}

#if JAM_WINDOWS
jam::File ShellIntegration::getOrCreateCygwinPty (const jam::File& directory)
{
    static const jam::String cygwinPtyHash { CAST_CYGWIN_PTY_HASH };

    jam::File cygwinPty;

    for (int resourceIndex { 0 }; resourceIndex < BinaryData::namedResourceListSize; ++resourceIndex)
    {
        const char* resourceName { BinaryData::namedResourceList[resourceIndex] };

        if (jam::File::createFileWithoutCheckingPath (BinaryData::getNamedResourceOriginalFilename (resourceName)).hasFileExtension (files::archiveExtension.toString()))
        {
            int resourceSize { 0 };
            const char* resourceData { BinaryData::getNamedResource (resourceName, resourceSize) };
            cygwinPty = jam::ZipFile::getOrCreateUncompressed (resourceData, static_cast<size_t> (resourceSize), directory, cygwinPtyHash);
        }
    }

    return cygwinPty;
}
#endif

jam::String ShellIntegration::getShellKey (std::string_view shell)
{
    return jam::File::createFileWithoutCheckingPath (shell).getFileNameWithoutExtension();
}

static const auto& getShellEnvironments()
{
    static constexpr std::string_view zdotdirVariable { "ZDOTDIR" };
    static constexpr std::string_view origZdotdirVariable { "EMPTY_ORIG_ZDOTDIR" };
    static constexpr std::string_view envVariable { "ENV" };
    static constexpr std::string_view bashInjectVariable { "EMPTY_BASH_INJECT" };
    static constexpr std::string_view bashUnexportHistfileVariable { "EMPTY_BASH_UNEXPORT_HISTFILE" };
    static constexpr std::string_view promptVariable { "PROMPT" };
    static constexpr std::string_view cmdPromptValue { "$E]7;file:///$P$E\\$E]133;A$E\\$P$G$E]133;B$E\\" };
    static constexpr std::string_view enabledValue { "1" };

    static const auto shellEnvironments ([]
    {
        jam::Function::Map<jam::String, jam::Function::pointerCapacity, jam::HashMap<jam::String, jam::String> (const jam::File&)> map;

        map.add (jam::String { zshShell },
            [] (const jam::String&, const jam::File& directory)
            {
                jam::HashMap<jam::String, jam::String> environment;
                const auto parentZdotdir { jam::SystemStats::getEnvironmentVariable (zdotdirVariable) };

                if (parentZdotdir.isNotEmpty())
                    environment.set (jam::String { origZdotdirVariable }, parentZdotdir);

                environment.set (jam::String { zdotdirVariable }, directory.getChildFile (zshDirectory).getFullPathName());
                return environment;
            });
        map.add (jam::String { bashShell },
            [] (const jam::String&, const jam::File& directory)
            {
                jam::HashMap<jam::String, jam::String> environment;

                environment.set (jam::String { envVariable }, directory.getChildFile (files::bashIntegration.toString()).getFullPathName());
                environment.set (jam::String { bashInjectVariable }, jam::String { enabledValue });
                environment.set (jam::String { bashUnexportHistfileVariable }, jam::String { enabledValue });
                return environment;
            });
        map.add (jam::String { cmdShell },
            [] (const jam::String&, const jam::File&)
            {
                jam::HashMap<jam::String, jam::String> environment;

                environment.set (jam::String { promptVariable }, jam::String { cmdPromptValue });
                return environment;
            });
        return map;
    }());

    return shellEnvironments;
}

jam::HashMap<jam::String, jam::String> ShellIntegration::getShellEnvironment (std::string_view shell, const jam::File& directory)
{
    static constexpr std::string_view enabledValue { "1" };
    static constexpr std::string_view chereInvokingVariable { "CHERE_INVOKING" };

    if (isShellIntegrated())
    {
        const auto& shellEnvironments { getShellEnvironments() };
        const auto key { getShellKey (shell) };
        auto environment (shellEnvironments.contains (key) ? shellEnvironments.get (key, directory) : jam::HashMap<jam::String, jam::String> {});

        environment.set (jam::String { chereInvokingVariable }, jam::String { enabledValue });
        return environment;
    }

    return {};
}

jam::String ShellIntegration::getShellArguments (std::string_view shell, const jam::File& directory)
{
    static const auto shellArguments ([] {
        jam::Function::Map<jam::String, jam::Function::pointerCapacity, jam::String (const jam::File&)> shellArguments;
        const auto getPowershellArguments { [] (const jam::String&, const jam::File& directory)
                                         {
                                             jam::String arguments { "-NoLogo -NoProfile -NoExit -Command \". " };
                                             jam::String::appendQuoted (arguments, directory.getChildFile (files::powershellIntegration.toString()).getFullPathName(), static_cast<char> (Chars::singleQuote), powershellEscapedQuote);
                                             arguments += '"';
                                             return arguments;
                                         } };

        shellArguments.add (jam::String { bashShell }, [] (const jam::String&, const jam::File&) { return jam::String { "--posix" }; });
        shellArguments.add (jam::String { powershellShell }, getPowershellArguments);
        shellArguments.add (jam::String { pwshShell }, getPowershellArguments);
        return shellArguments;
    }());

    const auto key { getShellKey (shell) };

    if (isShellIntegrated() and shellArguments.contains (key)) return shellArguments.get (key, directory);

    return {};
}

void ShellIntegration::appendPath (jam::String& output, std::string_view shell, std::string_view path)
{
    static constexpr std::string_view posixEscapedQuote { "'\\''" };

    static constexpr std::string_view cmdEscapedQuote { "\"\"" };

    static const auto quotedPaths ([] {
        jam::Function::Map<jam::String, jam::Function::pointerCapacity, void (jam::String&, std::string_view)> quotedPaths;
        const auto appendPowershellPath { [] (const jam::String&, jam::String& output, std::string_view path)
                                          {
                                              jam::String::appendQuoted (output, path, static_cast<char> (Chars::singleQuote), powershellEscapedQuote);
                                          } };

        quotedPaths.add (jam::String { powershellShell }, appendPowershellPath);
        quotedPaths.add (jam::String { pwshShell }, appendPowershellPath);
        quotedPaths.add (jam::String { cmdShell },
            [] (const jam::String&, jam::String& output, std::string_view path)
            {
                jam::String::appendQuoted (output, path, static_cast<char> (Chars::doubleQuote), cmdEscapedQuote);
            });
        return quotedPaths;
    }());

    const auto key { getShellKey (shell) };

    if (quotedPaths.contains (key)) quotedPaths.get (key, output, path);
    else jam::String::appendQuoted (output, path, static_cast<char> (Chars::singleQuote), posixEscapedQuote);
}

jam::File ShellIntegration::getLocalFile (std::string_view urlText)
{
    static constexpr std::string_view fileTripleSlash { "file:///" };

    if (urlText.size() >= fileTripleSlash.size()
        and urlText.substr (0, fileTripleSlash.size()).compare (fileTripleSlash) == 0
        and urlText.find (static_cast<char> (Chars::backslash)) != std::string_view::npos)
    {
        return jam::File { urlText.substr (fileTripleSlash.size()) };
    }

    return jam::URL { urlText }.getLocalFile();
}

bool ShellIntegration::hasSilentDirectorySwitch (std::string_view shell, std::string_view command)
{
    if (isShellIntegrated() and jam::Identifier { command } == Id::cd)
    {
        static const jam::Strings silentSwitchShells { zshShell, bashShell };
        const auto key { getShellKey (shell) };
        return silentSwitchShells.contains (key);
    }

    return false;
}

static const auto& getDirectoryFlags()
{
    static constexpr std::string_view cmdDriveFlag { " /d" };

    static const auto directoryFlags ([]
    {
        jam::Function::Map<jam::String, jam::Function::pointerCapacity, void (jam::String&, std::string_view)> map;

        map.add (jam::String { cmdShell },
            [] (const jam::String&, jam::String& output, std::string_view command)
            {
                if (jam::Identifier { command } == Id::cd)
                    output += cmdDriveFlag;
            });
        return map;
    }());

    return directoryFlags;
}

void ShellIntegration::appendDirectoryCommand (jam::String& output, std::string_view shell, std::string_view command, std::string_view path, bool clearLine)
{
    static constexpr std::string_view silentDirectoryPrefix { "\x1b[2000~" };
    static constexpr char bellCharacter { '\a' };

    if (hasSilentDirectorySwitch (shell, command))
    {
        EXPECT (not hasControlByte (path));
        output += silentDirectoryPrefix;
        output += path;
        jam::String::appendByte (output, bellCharacter);
    }
    else
    {
        if (clearLine)
            output += getClearLineBytes (shell);

        output += command;
        const auto& directoryFlags { getDirectoryFlags() };
        const auto key { getShellKey (shell) };

        if (directoryFlags.contains (key))
            directoryFlags.get (key, output, command);

        jam::Codec::Utf8::appendEncoded (output, Chars::space);
        appendPath (output, shell, path);
        jam::Codec::Utf8::appendEncoded (output, Chars::carriageReturn);
    }
}

std::string_view ShellIntegration::getClearLineBytes (std::string_view shell)
{
    static constexpr std::string_view windowsClearLine { "\x1b" };
    static constexpr std::string_view posixClearLine { "\x05\x15" };

    static const auto clearSequences ([] {
        jam::Function::Map<jam::String, jam::Function::pointerCapacity, std::string_view()> map;
        const auto getWindowsClear { [] (const jam::String&) -> std::string_view { return windowsClearLine; } };

        map.add (jam::String { powershellShell }, getWindowsClear);
        map.add (jam::String { pwshShell }, getWindowsClear);
        map.add (jam::String { cmdShell }, getWindowsClear);
        return map;
    }());

    const auto key { getShellKey (shell) };

    if (clearSequences.contains (key))
        return clearSequences.get (key);

    return posixClearLine;
}

bool ShellIntegration::hasControlByte (std::string_view path)
{
    return std::any_of (path.begin(), path.end(), [] (char byte) { return std::iscntrl (static_cast<unsigned char> (byte)) != 0; });
}
