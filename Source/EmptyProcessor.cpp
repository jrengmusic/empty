#include "EmptyView.h"
#include "EmptyProcessor.h"
#include "ShellIntegration.h"

EmptyProcessor::EmptyProcessor()
    : AudioProcessor (jam::PluginHostType::getPluginLoadedAs() == jam::AudioProcessor::WrapperType::standalone
                          ? BusesProperties()
                          : BusesProperties()
                                .withInput ("Input", jam::AudioChannelSet::stereo(), true)
                                .withOutput ("Output", jam::AudioChannelSet::stereo(), true))
{
    registerPromptRules();
    const auto settings { layout.getOrCreateSettings() };

    layout.populateTree (model, settings);

    {
#if JAM_USING_PROFILER
        const jam::Profiler::Zone zone { Id::styleRegisterStyle };
#endif
        styleManager.create (jam::ResourceFetchers { BinaryData::fetcher }, settings);
    }

    jam::StyleManager::setAppearance (styleManager->getDefaultStyle(), model.getAppearance());
    auto terminal { model.getProperties().getChildWithName (jam::Identifier::toType (Id::terminal)) };

    applyRule (
        Id::size,
        [] (jam::Properties& tree)
        {
            const auto uiSize { jam::ViewManager::getUISize<jam::MarkdownDocument> (files::viewLayout) };

            tree.setProperty (Id::width, uiSize.getWidth(), nullptr);
            tree.setProperty (Id::height, uiSize.getHeight(), nullptr);
        },
        terminal);

    model.getProperties().setProperty (Id::uuid, jam::UUID {}.value, nullptr);

    applyRule (
        Id::server,
        [] (jam::PropertiesConnection&)
        {
        },
        connection);

    model.getProperties().addListener (this);
#if JAM_USING_PROFILER
    processorLayout.reset();
#endif
}

EmptyProcessor::~EmptyProcessor()
{
#if JAM_USING_PROFILER
    processorDelete.emplace (Id::processorDelete);
#endif
    model.getProperties().removeListener (this);
}

jam::String EmptyProcessor::getName() const
{
    return jam::String { ProjectInfo::projectName };
}

bool EmptyProcessor::acceptsMidi() const noexcept
{
    return false;
}

bool EmptyProcessor::producesMidi() const noexcept
{
    return false;
}

double EmptyProcessor::getTailLengthSeconds() const noexcept
{
    return 0.0;
}

void EmptyProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    jam::ignoreUnused (sampleRate, samplesPerBlock);
#if JAM_USING_PROFILER
    const jam::Profiler::Zone zone { Id::processorPrepare };
#endif
    terminalProcessor.prepare();
}

void EmptyProcessor::releaseResources()
{
#if JAM_USING_PROFILER
    const jam::Profiler::Zone zone { Id::processorRelease };
#endif
    terminalProcessor.releaseResources();
}

bool EmptyProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto output { layouts.getMainOutputChannelSet() };

    return (output == jam::AudioChannelSet::mono() or output == jam::AudioChannelSet::stereo())
           and output == layouts.getMainInputChannelSet();
}

bool EmptyProcessor::supportsDoublePrecisionProcessing() const noexcept
{
    return true;
}

template<typename SampleType>
void EmptyProcessor::process (jam::AudioBuffer<SampleType>& buffer)
{
    jam::ScopedNoDenormals noDenormals;
    const auto numInputChannels { getTotalNumInputChannels() };
    const auto numOutputChannels { getTotalNumOutputChannels() };

    for (auto channelIndex { numInputChannels }; channelIndex < numOutputChannels; ++channelIndex)
        buffer.clear (channelIndex, 0, buffer.getNumSamples());
}

void EmptyProcessor::processBlock (jam::AudioBuffer<float>& buffer, jam::MidiBuffer& midiMessages)
{
    jam::ignoreUnused (midiMessages);
    process (buffer);
}

void EmptyProcessor::processBlock (jam::AudioBuffer<double>& buffer, jam::MidiBuffer& midiMessages)
{
    jam::ignoreUnused (midiMessages);
    process (buffer);
}

bool EmptyProcessor::hasEditor() const noexcept
{
    return true;
}

std::unique_ptr<jam::AudioProcessorEditor> EmptyProcessor::createEditor()
{
#if JAM_USING_PROFILER
    const jam::Profiler::Zone zone { Id::processorEditor };
#endif
    return std::make_unique<EmptyView> (model, layout, *this);
}

jam::MemoryBlock EmptyProcessor::getStateInformation() const
{
    const auto& document { *jam::MarkdownDocument::getOrCreate (
        files::parametersLayout) };
    auto state (model.copyState());
    const auto terminalSnapshot (terminalProcessor.getModel().copyState());
    auto terminal { state.getChildWithName (jam::Identifier::toType (Id::terminal)) };

    terminal.copyPropertiesAndChildrenFrom (terminalSnapshot, nullptr);

    for (auto* row : document.getTableRows (Id::model))
        if (document.hasTableValue (*row, Id::runtime))
            terminal.removeProperty (row->id, nullptr);

    if (wrapperType == jam::AudioProcessor::WrapperType::standalone)
        terminal.removeProperty (Id::cwd, nullptr);

    terminal.removeChild (
        terminal.getChildWithName (jam::Identifier::toType (Id::gridStarts)), nullptr);
    terminal.removeChild (
        terminal.getChildWithName (jam::Identifier::toType (Id::prompts)), nullptr);
    jam::MemoryBlock block;
    jam::MemoryOutputStream stream { block, false };
    state.writeToStream (stream);
    return block;
}

void EmptyProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto state { jam::Properties::readFromData (data, sizeInBytes) }; state.isValid() and state.hasProperty (Id::uuid))
    {
        jam::Properties::applyFunctionRecursively (state, [] (jam::Properties& tree) -> bool
        {
            if (tree.hasProperty (Id::uuid))
                tree.setProperty (Id::uuid, jam::UUID {}.value, nullptr);

            return false;
        });

        suspendProcessing (true);
        terminalProcessor.setState (state);
        model.setState (state);
        layout.setMessage (model, layout.getOrCreateSettings());
        terminalProcessor.prepare();
        suspendProcessing (false);
    }
}

const jam::Function::Map<jam::Identifier, jam::Function::pointerCapacity, void (EmptyProcessor&, jam::Properties&)>& EmptyProcessor::getPropertyEvents()
{
    static const auto propertyEvents ([]
    {
        jam::Function::Map<jam::Identifier, jam::Function::pointerCapacity, void (EmptyProcessor&, jam::Properties&)> map;

        map.add (Id::numPrompts, [] (const jam::Identifier&, EmptyProcessor& processor, jam::Properties&)
        {
#if JAM_USING_PROFILER
            processor.launchPrompt.reset();
#endif
            processor.terminalProcessor.setPromptSnapshot();
        });
        map.add (Id::numGitUpdates, [] (const jam::Identifier&, EmptyProcessor& processor, jam::Properties&)
        {
            processor.terminalProcessor.setActivePromptGit();
        });
        map.add (Id::winsize, [] (const jam::Identifier&, EmptyProcessor& processor, jam::Properties&)
        {
            processor.terminalProcessor.prepare();
        });
        map.add (Id::cwd, [] (const jam::Identifier&, EmptyProcessor& processor, jam::Properties& tree)
        {
            const auto cwdText { jam::PropertyConvert::toString (tree.getProperty (Id::cwd)) };

            if (ShellIntegration::isFileUri (cwdText))
            {
                const bool isFrecencyEnabled { jam::PropertyConvert::toBool (processor.styleManager->getDefaultStyle().getDisplayStyle (Id::frecency, jam::PropertyValue { true })) };
                processor.terminalProcessor.setCurrentDirectory (ShellIntegration::getLocalFile (cwdText), isFrecencyEnabled);

                if (not jam::PropertyConvert::toBool (tree.getProperty (Id::isRecording)))
                    processor.terminalProcessor.setPromptSnapshot();
            }
        });
        return map;
    }());

    return propertyEvents;
}

void EmptyProcessor::propertyChanged (jam::Properties& tree, const jam::Identifier& property)
{
    const auto& propertyEvents { getPropertyEvents() };

    if (propertyEvents.contains (property))
        propertyEvents.get (property, *this, tree);

    static const std::array hostRows { Id::title, Id::foregroundProcess, Id::cwd,
                                       Id::zoom,  Id::shellExited,       Id::markdownFile };

    if (std::find (hostRows.begin(), hostRows.end(), property) != hostRows.end())
        updateHostDisplay (ChangeDetails { false, true, false, true });
}

void EmptyProcessor::propertiesRedirected (jam::Properties& tree)
{
    tree.addListener (this);
}

EmptyTerminalProcessor& EmptyProcessor::getTerminalProcessor() noexcept
{
    return terminalProcessor;
}

jam::AudioProcessorParameter* EmptyProcessor::getBypassParameter() const noexcept
{
    return model.getParameter (jam::String::toTag (Id::bypass));
}

static constexpr int maxPromptLine { 2 };

static void addPromptRowFailures (const jam::ConfigDocument& config,
                                  const jam::Document::Element& table,
                                  const jam::Document::Element& row,
                                  const jam::SharedInstance<map::ColourId>& colourIds,
                                  jam::Strings& failures)
{
    const jam::String lineText { config.getTableValue (row, Id::line) };
    const int lineValue { lineText.getIntValue() };

    if (lineText.isEmpty() or lineValue < 0 or lineValue > maxPromptLine)
        failures.add (jam::MarkdownValidator::getLocation (table, row, Id::line.toStringView()) + ": line must be 0.." + jam::String { maxPromptLine });

    const jam::String alignText { config.getTableValue (row, Id::align) };

    if (alignText.compareIgnoreCase (Id::left.toStringView()) != 0 and alignText.compareIgnoreCase (Id::right.toStringView()) != 0)
        failures.add (jam::MarkdownValidator::getLocation (table, row, Id::align.toStringView()) + ": align must be left or right");

    const jam::String colourText { config.getTableValue (row, Id::colour) };
    const jam::Identifier colourKey { jam::String::toWords (colourText) };

    if (not colourIds->contains (colourKey))
        failures.add (jam::MarkdownValidator::getLocation (table, row, Id::colour.toStringView()) + ": unknown colour id " + colourText);
}

void EmptyProcessor::registerPromptRules()
{
    layout.addRules ([] (jam::PluginEditorLayout::Rules& rules)
    {
        rules.add (jam::String { Id::prompt.toString() }, [] (const jam::String&, const jam::Document& document) -> jam::Result
        {
            const auto& config { static_cast<const jam::ConfigDocument&> (document) };
            const jam::SharedInstance<map::ColourId> colourIds { std::in_place };
            jam::Strings failures;

            for (const auto* table : config.getTables())
            {
                if (table->id == Id::prompt)
                {
                    for (const auto* row : config.getTableRows (*table))
                        addPromptRowFailures (config, *table, *row, colourIds, failures);
                }
            }

            return failures.isEmpty() ? jam::Result::ok() : jam::Result::fail (failures.joinIntoString ("\n"));
        });
    });
}

std::unique_ptr<jam::AudioProcessor> createPluginFilter()
{
    return std::make_unique<EmptyProcessor>();
}
