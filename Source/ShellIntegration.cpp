#include "ShellIntegration.h"

static constexpr std::string_view zshDirectory { "zsh" };
static constexpr std::string_view bashShell { "bash" };
static constexpr std::string_view powershellShell { "powershell" };
static constexpr std::string_view pwshShell { "pwsh" };
static constexpr std::string_view powershellEscapedQuote { "''" };

bool ShellIntegration::isShellIntegrated()
{
    const auto text { jam::ParameterManager::getInstance()->getDefaultValueForSettings (jam::String::toTag (Id::shellIntegration), Id::tokenTrue.toStringView()) };

    return jam::Identifier { text } == Id::tokenTrue;
}

jam::File ShellIntegration::getStartDirectory()
{
    static constexpr char homePrefix { '~' };
    static constexpr std::string_view pathSeparators { "/\\" };

    const auto homeDirectory { jam::File::getUserHomeDirectory() };
    const auto startDirectory { jam::ParameterManager::getInstance()->getDefaultValueForSettings (jam::String::toTag (Id::startDirectory), homeDirectory.getFullPathName()) };

    if (startDirectory.startsWith (homePrefix))
    {
        const auto trimmed { std::string_view { startDirectory }.substr (1) };
        const auto firstNonSep { trimmed.find_first_not_of (pathSeparators) };
        return homeDirectory.getChildFile (firstNonSep == std::string_view::npos ? std::string_view {} : trimmed.substr (firstNonSep));
    }

    return homeDirectory.getChildFile (startDirectory);
}

void ShellIntegration::addShellScripts (const jam::File& directory)
{
    static constexpr std::string_view zshIntegrationFile { "eve-integration" };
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

jam::HashMap<jam::String, jam::String> ShellIntegration::getShellEnvironment (std::string_view shell, const jam::File& directory)
{
    static constexpr std::string_view enabledValue { "1" };

    static const auto shellEnvironments ([] {
        static constexpr std::string_view zshShell { "zsh" };
        static constexpr std::string_view zdotdirVariable { "ZDOTDIR" };

        jam::Function::Map<jam::String, jam::Function::pointerCapacity, jam::HashMap<jam::String, jam::String> (const jam::File&)> shellEnvironments;

        shellEnvironments.add (jam::String { zshShell },
            [] (const jam::String&, const jam::File& directory)
            {
                jam::HashMap<jam::String, jam::String> environment;
                const auto parentZdotdir { jam::SystemStats::getEnvironmentVariable (zdotdirVariable) };

                if (parentZdotdir.isNotEmpty())
                    environment.set ("EVE_ORIG_ZDOTDIR", parentZdotdir);

                environment.set (jam::String { zdotdirVariable }, directory.getChildFile (zshDirectory).getFullPathName());
                return environment;
            });
        shellEnvironments.add (jam::String { bashShell },
            [] (const jam::String&, const jam::File& directory)
            {
                jam::HashMap<jam::String, jam::String> environment;

                environment.set ("ENV", directory.getChildFile (files::bashIntegration.toString()).getFullPathName());
                environment.set ("EVE_BASH_INJECT", jam::String { enabledValue });
                environment.set ("EVE_BASH_UNEXPORT_HISTFILE", jam::String { enabledValue });
                return environment;
            });
        return shellEnvironments;
    }());

    if (isShellIntegrated())
    {
        const auto key { getShellKey (shell) };
        auto environment (shellEnvironments.contains (key) ? shellEnvironments.get (key, directory) : jam::HashMap<jam::String, jam::String> {});

        environment.set ("CHERE_INVOKING", jam::String { enabledValue });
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

    static const auto quotedPaths ([] {
        jam::Function::Map<jam::String, jam::Function::pointerCapacity, void (jam::String&, std::string_view)> quotedPaths;
        const auto appendPowershellPath { [] (const jam::String&, jam::String& output, std::string_view path)
                                          {
                                              jam::String::appendQuoted (output, path, static_cast<char> (Chars::singleQuote), powershellEscapedQuote);
                                          } };

        quotedPaths.add (jam::String { powershellShell }, appendPowershellPath);
        quotedPaths.add (jam::String { pwshShell }, appendPowershellPath);
        return quotedPaths;
    }());

    const auto key { getShellKey (shell) };

    if (quotedPaths.contains (key)) quotedPaths.get (key, output, path);
    else jam::String::appendQuoted (output, path, static_cast<char> (Chars::singleQuote), posixEscapedQuote);
}

bool ShellIntegration::hasControlByte (std::string_view path)
{
    return std::any_of (path.begin(), path.end(), [] (char byte) { return std::iscntrl (static_cast<unsigned char> (byte)) != 0; });
}
