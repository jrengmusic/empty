/**
 * @file EmptyProcessor.h
 * @brief Root `jam::AudioProcessor` and ENAX client entry point for `empty`.
 */
#pragma once
#include "EmptyTerminalProcessor.h"

/**
 * @class EmptyProcessor
 * @brief Owns the `empty` plugin state, layout rules, ENAX bridge, and `EmptyTerminalProcessor` chain.
 *
 * DAW and ENAX hosts drive plugins through `jam::AudioProcessor`, while terminal I/O must never block audio callbacks.
 * `EmptyProcessor` passes audio straight through on the audio thread.
 * `EmptyTerminalProcessor` runs PTY I/O, VT decoding, git status jobs, and frecency updates on its own clock.
 *
 * Hosts construct `EmptyProcessor` through `createPluginFilter()`.
 * Call `getTerminalProcessor()` when binding `EmptyView` to the terminal lanes.
 *
 * @code{.cpp}
 * auto processor { createPluginFilter() };
 * processor->prepareToPlay (48000.0, 512);
 * @endcode
 *
 * @see EmptyTerminalProcessor, EmptyView
 */
class EmptyProcessor
    : public jam::AudioProcessor
    , public jam::ENAXClientExtensions
    , private jam::Properties::Listener
{
public:
    /**
     * @brief Registers `## prompt` validation rules, populates `model` from settings, assigns an instance `UUID`, and connects ENAX.
     *
     * Configures zero audio buses in standalone mode and stereo pass-through buses in plugin wrappers.
     */
    EmptyProcessor();

    /**
     * @brief Removes this listener from `model.getProperties()` before members destroy in reverse declaration order.
     *
     * In profile builds, opens the `processorDelete` zone first to measure member teardown duration.
     */
    ~EmptyProcessor() override;

    /**
     * @brief Prepares `terminalProcessor`, which opens the PTY and starts its `VirtualDevice` clock once `winsize` is valid.
     *
     * @param sampleRate       Host audio sample rate in Hz, unused by the terminal clock.
     * @param samplesPerBlock  Host audio block size in frames, unused by the terminal clock.
     */
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;

    /**
     * @brief Stops and closes the `VirtualDevice` clock on `terminalProcessor` while keeping the PTY session open.
     */
    void releaseResources() override;

    /**
     * @brief Accepts mono or stereo main bus layouts with identical input and output channel sets.
     *
     * @param layouts  Candidate input and output channel sets that the host queries.
     * @return         `true` when main output is mono or stereo and equals main input.
     */
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    /**
     * @brief Reports `true` because `processBlock()` handles both `float` and `double` audio buffers.
     *
     * @return Always `true`.
     */
    bool supportsDoublePrecisionProcessing() const noexcept override;

    /** @brief Passes 32-bit audio input channels through unchanged and clears extra output channels. */
    void processBlock (jam::AudioBuffer<float>&, jam::MidiBuffer&) override;
    /** @brief Passes 64-bit audio input channels through unchanged and clears extra output channels. */
    void processBlock (jam::AudioBuffer<double>&, jam::MidiBuffer&) override;

    /**
     * @brief Reports `true` because `empty` always supplies `EmptyView` as its editor.
     *
     * @return Always `true`.
     */
    bool hasEditor() const noexcept override;

    /**
     * @brief Returns the product name (`"empty"`).
     *
     * @return Product name string from `ProjectInfo::projectName`.
     */
    jam::String getName() const override;

    /**
     * @brief Reports `false` because terminal input comes from `EmptyView` key events, not MIDI.
     *
     * @return Always `false`.
     */
    bool acceptsMidi() const noexcept override;

    /**
     * @brief Reports `false` because `empty` produces no MIDI output.
     *
     * @return Always `false`.
     */
    bool producesMidi() const noexcept override;

    /**
     * @brief Reports zero tail length because audio pass-through adds no delay.
     *
     * @return Always `0.0`.
     */
    double getTailLengthSeconds() const noexcept override;

    /**
     * @brief Serialises persistent model state into a binary block for host session storage.
     *
     * Copies live atomic values from `terminalProcessor.getModel()` and removes rows marked `runtime` in `parameters.md`.
     * Removes `Id::cwd` in standalone mode and omits the transient `gridStarts` and `prompts` children.
     *
     * @return Binary `jam::Properties` snapshot.
     */
    jam::MemoryBlock getStateInformation() const override;

    /**
     * @brief Restores persistent model state from @p data on the message thread.
     *
     * Ignores invalid bytes or trees without `Id::uuid`.
     * Assigns fresh `UUID` values, suspends audio processing, restores `terminalProcessor` and `model`, and refreshes config messages.
     * Calls `terminalProcessor.prepare()` before resuming audio processing.
     *
     * @param data         Bytes that `getStateInformation()` wrote.
     * @param sizeInBytes  Byte count of @p data.
     */
    void setStateInformation (const void* data, int sizeInBytes) override;

    /**
     * @brief Returns the owned `EmptyTerminalProcessor` chain so `EmptyView` can bind terminal lanes and state.
     *
     * @return Mutable reference to `terminalProcessor`.
     */
    EmptyTerminalProcessor& getTerminalProcessor() noexcept;

    /**
     * @brief Returns the host-automatable bypass parameter from `model`.
     *
     * @return Pointer to the `bypass` parameter.
     */
    jam::AudioProcessorParameter* getBypassParameter() const noexcept override;

private:
    /**
     * @brief Keeps input channels intact and clears any output channel beyond `getTotalNumInputChannels()`.
     *
     * Runs on the real-time audio thread with denormals disabled and zero allocations.
     *
     * @tparam SampleType  `float` or `double`.
     * @param buffer       Host audio buffer for the current block.
     */
    template<typename SampleType>
    void process (jam::AudioBuffer<SampleType>& buffer);

    /**
     * @brief Creates a new `EmptyView` bound to `model`, `layout`, and this processor.
     *
     * @return Owned `EmptyView` editor instance.
     */
    std::unique_ptr<jam::AudioProcessorEditor> createEditor() override;

    /**
     * @brief Dispatches `model` property changes through `getPropertyEvents()` and notifies the host on display rows.
     *
     * Calls `updateHostDisplay()` when `title`, `foregroundProcess`, `cwd`, `zoom`, `shellExited`, or `markdownFile` changes.
     *
     * @param tree      Subtree whose property changed.
     * @param property  Identifier of the changed property.
     */
    void propertyChanged (jam::Properties& tree, const jam::Identifier& property) override;

    /**
     * @brief Re-attaches this listener after `setStateInformation()` replaces the root `Properties` tree.
     *
     * @param tree  New state tree after redirection.
     */
    void propertiesRedirected (jam::Properties& tree) override;

    Generated generated; ///< Initialises generated static identifiers and binary resource tables before other members.

#if JAM_USING_PROFILER
    jam::SharedInstance<jam::Profiler> profiler { std::in_place, jam::Profiler::defaultCapacity }; ///< Process-wide profiler registry active in profile builds.
    std::optional<jam::Profiler::Zone> processorDelete;                                            ///< Measures destructor duration across member teardown.
    std::optional<jam::Profiler::Zone> launchPrompt { std::in_place, Id::launchPrompt };           ///< Spans startup until the first `Id::numPrompts` event arrives.
    std::optional<jam::Profiler::Zone> processorLayout { std::in_place, Id::processorLayout };     ///< Measures constructor layout and theme setup.
#endif

#if JAM_DEBUG
    jam::Logger logger { jam::File::getDebugLog() }; ///< Writes debug-build `LOG` output to the platform debug log file.
#endif

    /** @brief Loads and validates `display.md` layout and settings rules, routing fallback errors through `Id::engine`. */
    jam::PluginEditorLayout layout {
        jam::PluginEditorLayout::create<jam::SettingsDocument<jam::ConfigDocument>> (
            BinaryData::fetcher,
            files::viewLayout,
            files::viewLayout.toString(),
            [this] (const auto& fallback)
            {
                applyRule (Id::engine, fallback);
            })
    };

    /** @brief Reads and writes persistent user settings in `empty/display.md` via `ConfigDocument`. */
    jam::ParameterManager parameterManager {
        jam::String { ProjectInfo::projectName },
        files::markdownSettingsDirectory,
        files::markdownSettingsFileName,
        &jam::SettingsDocument<jam::ConfigDocument>::getSettingsValue,
        &jam::SettingsDocument<jam::ConfigDocument>::setSettingsValue
    };

    /** @brief Root `AudioModel` built from `parameters.md`; outlives `terminalProcessor` and `connection`. */
    jam::AudioModel model { parameterManager,
                            *this,
                            jam::ParameterLayout::get (*jam::MarkdownDocument::getOrCreate (
                                files::parametersLayout)) };

    jam::SharedInstance<jam::StyleManager> styleManager; ///< Shared style manager supplying `display.md` flags such as `frecency`.

    /** @brief Lock-free PTY and VT decoder chain; declared after `model` so C++ destroys it before `model`. */
    EmptyTerminalProcessor terminalProcessor { *this, model };

    /**
     * @brief ENAX IPC state bridge that synchronises `model.getProperties()` with an `END` host server.
     *
     * Declared after `model` so it disconnects before `model` destroys, and follows tree redirects automatically.
     */
    jam::PropertiesConnection connection { model.getProperties() };

    /**
     * @brief Registers `ConfigDocument` validation rules for `## prompt` tables (`line` in `0..2`, `align`, `colour`).
     */
    void registerPromptRules();

    /**
     * @brief Returns the static dispatch table for `numPrompts`, `numGitUpdates`, `winsize`, and `cwd` property changes.
     *
     * @return Immutable `jam::Function::Map` keyed by property `jam::Identifier`.
     */
    static const jam::Function::Map<jam::Identifier, jam::Function::pointerCapacity, void (EmptyProcessor&, jam::Properties&)>& getPropertyEvents();

    //==============================================================================
    JAM_DECLARE_NON_COPYABLE (EmptyProcessor)
};
