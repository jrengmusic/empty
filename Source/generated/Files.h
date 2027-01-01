/*******************************************************************************
                        Codegen Annotated Source of Truth
————————————————————————————————————————————————————————————————————————————————

            ░░████████████░░████████████░░████████████░░████████████
            ░░████  ░░████░░████  ░░████░░████  ░░████    ░░████
            ░░████        ░░████  ░░████░░████            ░░████
            ░░████        ░░████████████░░████████████    ░░████
            ░░████        ░░████  ░░████        ░░████    ░░████
            ░░████  ░░████░░████  ░░████░░████  ░░████    ░░████
            ░░████████████░░████  ░░████░░████████████    ░░████

————————————————————————————————————————————————————————————————————————————————
                         FOR YOUR EYES ONLY, DO NOT EDIT
********************************************************************************/

#pragma once

namespace files
{
/*_____________________________________________________________________________*/

/** @brief Product layout file names. */

    extern const jam::Identifier viewLayout;               ///< Virgin settings, seeded to empty/display.md.
    extern const jam::Identifier settingsLayout;           ///< Settings dialog layout.
    extern const jam::Identifier parametersLayout;         ///< Parameter descriptor tables.
    extern const jam::Identifier markdownSettingsDirectory;///< User settings directory, relative to home.
    extern const jam::Identifier markdownSettingsFileName; ///< User settings file name on disk.
    extern const jam::Identifier upNormal;                 ///< Up-button normal icon.
    extern const jam::Identifier upOver;                   ///< Up-button over icon.
    extern const jam::Identifier upDown;                   ///< Up-button down icon.
    extern const jam::Identifier downNormal;               ///< Down-button normal icon.
    extern const jam::Identifier downOver;                 ///< Down-button over icon.
    extern const jam::Identifier downDown;                 ///< Down-button down icon.
    extern const jam::Identifier shellIntegrationDirectory;///< Shell hook folder, relative to the settings folder.
    extern const jam::Identifier zshEnvironment;           ///< zsh .zshenv that loads the empty hooks.
    extern const jam::Identifier zshIntegration;           ///< zsh empty hooks.
    extern const jam::Identifier bashIntegration;          ///< bash empty hooks.
    extern const jam::Identifier powershellIntegration;    ///< PowerShell empty hooks.
    extern const jam::Identifier shellCommand;             ///< Command that scripts run to reach empty.
    extern const jam::Identifier archiveExtension;         ///< Extension of the pty helper archive in the binary data.

/**______________________________END OF NAMESPACE______________________________*/
}// namespace files
