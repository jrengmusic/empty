#include "EmptyTerminalProcessor.h"
#include "TerminalMemoryTTY.h"
#include "ShellIntegration.h"

static constexpr int virtualBlockSize { 65536 };
static constexpr int transitRows { 1024 };
static constexpr int nullTerminatorBytes { 1 };
static constexpr int gridEventBytes { static_cast<int> (sizeof (int32_t)
                                                        + sizeof (int64_t)) };

static jam::String getDefaultShell()
{
#if JAM_WINDOWS
    return Id::defaultShellWindows.toString();
#else
    return jam::SystemStats::getEnvironmentVariable (Id::shellVariable, Id::defaultShell);
#endif
}

EmptyTerminalProcessor::EmptyTerminalProcessor (jam::AudioProcessor& processorToUse,
                                            jam::AudioModel& modelToUse)
    : processor (processorToUse)
    , model (modelToUse)
    , bypass (*model.getRawParameterValue (jam::String::toTag (Id::bypass)))
    , terminalModel (model.getProperties().getOrCreateChildWithName (jam::Identifier::toType (Id::terminal), nullptr))
{
    jam::ModelLayout::addParameters (
        terminalModel, *jam::MarkdownDocument::getOrCreate (files::parametersLayout), terminalTag);
    const auto* const backgroundParameter { terminalModel.getParameters().getRawValue (terminalTag, Id::background) };
    EXPECT (backgroundParameter != nullptr);
    background.emplace (*backgroundParameter);
    const auto* const syncOutputParameter { terminalModel.getParameters().getRawValue (terminalTag, Id::syncOutput) };
    EXPECT (syncOutputParameter != nullptr);
    syncOutput.emplace (*syncOutputParameter);
    registerEvents();
    registerUserInterfaceGetters();
    registerChainEvents();
}

EmptyTerminalProcessor::~EmptyTerminalProcessor()
{
    static constexpr int waitForever { -1 };

    if (gitWatcher != nullptr)
        gitWatcher->removeListener (this);

    gitPool.removeAllJobs (true, waitForever);
    releaseResources();
}

jam::Model& EmptyTerminalProcessor::getModel() noexcept
{
    return terminalModel;
}

const jam::Model& EmptyTerminalProcessor::getModel() const noexcept
{
    return terminalModel;
}

#if JAM_USING_PROFILER
jam::File EmptyTerminalProcessor::getManifestFile()
{
    return jam::File::getCurrentWorkingDirectory().getChildFile (
        jam::ApplicationBase::getCommandLineParameterArray().at (0));
}
#endif

void EmptyTerminalProcessor::setState (jam::Properties newState)
{
    const auto restored { newState.getChildWithName (terminalTag) };
    auto stateTree { terminalModel.getProperties() };

    if (restored.isValid())
    {
        for (const auto child : restored)
        {
            if (not stateTree.getChildWithName (child.getType()).isValid())
                stateTree.appendChild (child.createCopy(), nullptr);
        }

        if (restored.hasProperty (Id::cwd))
            terminalModel.setValue (terminalTag, Id::cwd, restored.getProperty (Id::cwd));

        terminalModel.setValuesFrom (restored);
        newState.removeChild (restored, nullptr);
    }

    stateTree.getParent().removeChild (stateTree, nullptr);
    newState.appendChild (stateTree, nullptr);
}

#if JAM_WINDOWS
jam::File EmptyTerminalProcessor::getRuntime (std::string_view program)
{
    const std::array<jam::File, 2> runtimes {
        { jam::File { jam::ParameterManager::getInstance()->getDefaultValueForSettings (
              jam::String::toTag (Id::msysRuntime), Id::defaultMsysRuntime) },
         jam::File { jam::ParameterManager::getInstance()->getDefaultValueForSettings (
              jam::String::toTag (Id::cygwinRuntime), Id::defaultCygwinRuntime) } }
    };
    const auto runtime { std::find_if (runtimes.begin(),
                                       runtimes.end(),
                                       [program] (const jam::File& file)
                                       {
                                           return jam::File::isAbsolutePath (program)
                                                  and jam::File { program }
                                                          .getParentDirectory()
                                                          .getChildFile (file.getFileName())
                                                          .existsAsFile();
                                       }) };

    return runtime != runtimes.end() ? *runtime : jam::File {};
}
#endif

std::unique_ptr<jam::TerminalTTY>
EmptyTerminalProcessor::createTTY (std::string_view program, const jam::File& directory)
{
#if JAM_WINDOWS
    const auto runtime { getRuntime (program) };
    std::unique_ptr<jam::TerminalTTY> platformTTY;

    if (runtime.getFullPathName().isNotEmpty())
    {
        platformTTY = std::make_unique<jam::TerminalCygwinTTY> (
            ShellIntegration::getOrCreateCygwinPty (directory), runtime);
    }
    else
    {
        auto windowsTTY { std::make_unique<jam::TerminalWindowsTTY>() };
        windowsTTY->setInputMode = [this] (int mode)
        {
            terminalModel.storeValue (terminalTag, Id::inputMode, mode);
        };
        windowsTTY->setOutputMode = [this] (int mode)
        {
            terminalModel.storeValue (terminalTag, Id::outputMode, mode);
        };
        platformTTY = std::move (windowsTTY);
    }
#else
    std::unique_ptr<jam::TerminalTTY> platformTTY { std::make_unique<jam::TerminalUnixTTY>() };
#endif

#if EMPTY_USING_REPLAY
    platformTTY = std::make_unique<TerminalMemoryTTY> (
        std::move (platformTTY),
        jam::PropertyConvert::toInt (getProfilerTable().getProperty (jam::Identifier::toType (Id::recordCapacity))));
#endif
    platformTTY->onBytesReady = [this] (int numSamples)
    {
#if JAM_USING_PROFILER
        const jam::Profiler::Zone zone { Id::deviceClock };
#endif
        device.clock (numSamples);
    };

    return platformTTY;
}

void EmptyTerminalProcessor::registerEvents()
{
    for (const auto& id : { Id::applicationCursor,
                            Id::bracketedPaste,
                            Id::mouseSgr,
                            Id::cursorVisible,
                            Id::alternateScreen,
                            Id::isRecording,
                            Id::shellExited,
                            Id::syncOutput,
                            Id::autoWrap,
                            Id::originMode,
                            Id::insertMode,
                            Id::isWrapPending,
                            Id::mouseTracking,
                            Id::cursorShape,
                            Id::keyboardFlags,
                            Id::cursor,
                            Id::numPrompts,
                            Id::activeLink,
                            Id::keyboardFlagsInactive,
                            Id::numKeyboardModesNormal,
                            Id::numKeyboardModesAlternate,
                            Id::savedCursorNormal,
                            Id::savedCursorAlternate })
    {
        events.add<int> (id,
                         [this] (const jam::Identifier& key, int value)
                         {
                             terminalModel.storeValue (terminalTag, key, value);
                         });
    }

    events.add<const char*, int> (
        Id::command,
        [this] (const jam::Identifier&, const char* name, int size)
        {
            if (size > 0)
                addToLane (commands, Id::numCommands, name, size);
        });

    events.add<const char*, int> (
        Id::finderRequest,
        [this] (const jam::Identifier&, const char* request, int size)
        {
            addToLane (finderRequests, Id::numFinderRequests, request, size);
        });

    for (const auto& id : { Id::preview, Id::title, Id::foregroundProcess, Id::cwd })
        events.add<const char*, int> (
            id,
            [this] (const jam::Identifier& key, const char* path, int size)
            {
                terminalModel.storeValue (terminalTag, key, std::string_view { path, static_cast<size_t> (size) });
            });

    events.add<int> (
        Id::exitStatus,
        [this] (const jam::Identifier&, int exitCode)
        {
            terminalModel.storeValue (terminalTag, Id::exitStatus, exitCode);
            const int64_t started { commandStartMilliseconds.exchange (0, std::memory_order_relaxed) };
            const int64_t now { jam::Time::currentTimeMillis() };
            const int64_t durationMs { started > 0 and now >= started ? now - started : 0 };

            terminalModel.storeValue (terminalTag, Id::commandDurationMs, durationMs);
        });
    registerImageEvents();
    registerGridEvents();
}

void EmptyTerminalProcessor::registerGridEvents()
{
    for (const auto& id : gridEventTypes)
        events.add<int64_t> (
            id,
            [this] (const jam::Identifier& key, int64_t line)
            {
                const auto index { static_cast<int> (std::distance (
                    gridEventTypes.begin(),
                    std::find (gridEventTypes.begin(), gridEventTypes.end(), key))) };

                EXPECT (index < static_cast<int> (gridEventTypes.size()));

                if (gridEventBytes <= gridEvents.getFreeSpace())
                {
                    gridEvents.writeInt (index);
                    gridEvents.writeInt64 (line);
                    gridEvents.flush();
                    terminalModel.storeValue (
                        terminalTag,
                        Id::numGridEvents,
                        terminalModel.getParameters().load<int64_t> (terminalTag, Id::numGridEvents) + 1);
                }
                else
                {
                    EXPECT_FALSE;
                }
            });
}

void EmptyTerminalProcessor::registerImageEvents()
{
    events.add<int64_t> (Id::clipboard,
                         [this] (const jam::Identifier&, int64_t image)
                         {
                             terminalModel.storeValue (terminalTag, Id::pendingClipboard, image);
                         });

    events.add<int64_t> (Id::outputBlock,
                         [this] (const jam::Identifier&, int64_t value)
                         {
                             const int64_t previous { terminalModel.getParameters().load<int64_t> (terminalTag, Id::outputBlock) };
                             terminalModel.storeValue (terminalTag, Id::outputBlock, value);

                             if (value > previous)
                             {
                                 commandStartMilliseconds.store (jam::Time::currentTimeMillis(), std::memory_order_relaxed);
                                 terminalModel.storeValue (terminalTag, Id::commandDurationMs, int64_t { 0 });
                             }
                         });

    for (const auto& id : { Id::previewBox,
                            Id::scrollingRegion,
                            Id::pen,
                            Id::savedPenNormal,
                            Id::savedPenAlternate,
                            Id::keyboardModesNormal,
                            Id::keyboardModesAlternate,
                            Id::syncStart,
                            Id::firstLine,
                            Id::endLine,
                            Id::closedLine,
                            Id::lineIndex,
                            Id::firstImage,
                            Id::endImage,
                            Id::imageIndex })
    {
        events.add<int64_t> (id,
                             [this] (const jam::Identifier& key, int64_t value)
                             {
                                 terminalModel.storeValue (terminalTag, key, value);
                             });
    }
}

void EmptyTerminalProcessor::applyCommands (
    const jam::FixedSizeFunction<jam::Function::pointerCapacity * 4, void (const jam::Identifier&)>& callback)
{
    applyToLane (commands, [&callback] (std::string_view name) { callback (jam::Identifier { name }); });
}

void EmptyTerminalProcessor::applyToLane (jam::ByteFIFO& lane, const jam::FixedSizeFunction<jam::Function::pointerCapacity * 4, void (std::string_view)>& callback)
{
    lane.applyPendingData (
        [&callback] (const char* data, int size)
        {
            const char* const end { data + size };
            const char* name { data };

            while (name < end)
            {
                const char* const terminator { std::find (
                    name, end, static_cast<char> (Chars::nullCharacter)) };

                EXPECT (terminator != end);
                callback (std::string_view { name, static_cast<size_t> (terminator - name) });
                name = terminator + nullTerminatorBytes;
            }

            return size;
        });
}

void EmptyTerminalProcessor::addToLane (jam::ByteFIFO& lane, const jam::Identifier& countId, const char* data, int size)
{
    const auto numBytes { size + nullTerminatorBytes };

    if (numBytes <= lane.getFreeSpace())
    {
        lane.write (data, static_cast<size_t> (size));
        lane.writeByte (static_cast<char> (Chars::nullCharacter));
        lane.flush();
        terminalModel.storeValue (
            terminalTag,
            countId,
            terminalModel.getParameters().load<int> (terminalTag, countId) + 1);
    }
    else
    {
        EXPECT_FALSE;
    }
}

void EmptyTerminalProcessor::applyFinderRequests (const jam::FixedSizeFunction<jam::Function::pointerCapacity * 4, void (std::string_view)>& callback)
{
    applyToLane (finderRequests, callback);
}

void EmptyTerminalProcessor::setGridEvents()
{
    static const jam::Identifier listsType { jam::Identifier::toType (Id::gridStarts) };

    static const std::array<void (*) (jam::Properties&, int64_t),
                            std::tuple_size_v<decltype (gridEventTypes)>>
        listUpdates {
            { [] (jam::Properties& lists, int64_t line)
              {
                  lists.appendChild (
                      jam::Properties { Id::gridStart, { { Id::value, jam::PropertyValue { line } } } }, nullptr);
                  lists.setProperty (Id::activeGridStart, jam::PropertyValue { line }, nullptr);
              }, [] (jam::Properties& lists, int64_t line)
              {
                  lists.removeChild (lists.getChildWithProperty (Id::value, jam::PropertyValue { line }), nullptr);
                  lists.setProperty (Id::activeGridStart,
                                     lists.getChild (lists.getNumChildren() - 1)
                                         .getProperty (Id::value, jam::PropertyValue { jam::ReflowDocument::noGridStart }),
                                     nullptr);
              } }
    };

    auto lists { terminalModel.getProperties().getOrCreateChildWithName (listsType, nullptr) };
    gridEvents.applyPendingData (
        [this, &lists] (const char* data, int size)
        {
            for (int offset { 0 }; offset < size; offset += gridEventBytes)
            {
                const auto index { static_cast<size_t> (
                    jam::ByteOrder::littleEndianInt (data + offset)) };
                const auto line { static_cast<int64_t> (
                    jam::ByteOrder::littleEndianInt64 (data + offset + sizeof (int32_t))) };

                listUpdates.at (index) (lists, line);
            }

            return size;
        });
    const auto firstLine { jam::PropertyConvert::toInt64 (terminalModel.getProperties().getProperty (Id::firstLine)) };

    while (lists.getNumChildren() > 0
           and jam::PropertyConvert::toInt64 (lists.getChild (0).getProperty (Id::value)) < firstLine)
        lists.removeChild (0, nullptr);

    if (jam::PropertyConvert::toInt64 (
            lists.getProperty (Id::activeGridStart, jam::PropertyValue { jam::ReflowDocument::noGridStart }))
        < firstLine)
        lists.setProperty (
            Id::activeGridStart,
            lists.getChild (0).getProperty (Id::value, jam::PropertyValue { jam::ReflowDocument::noGridStart }),
            nullptr);
}

void EmptyTerminalProcessor::registerUserInterfaceGetters()
{
    terminalGetters.add<jam::Swap& ()> (Id::swap, [this] (const jam::Identifier&) -> jam::Swap& { return swap; });
    terminalGetters.add<jam::FIFO& ()> (Id::liveSlots, [this] (const jam::Identifier&) -> jam::FIFO& { return liveSlots; });
    terminalGetters.add<const jam::Properties& ()> (Id::terminal, [this] (const jam::Identifier&) -> const jam::Properties& { return terminalModel.getProperties(); });
    terminalGetters.add<jam::Parameters& ()> (Id::parameter, [this] (const jam::Identifier&) -> jam::Parameters& { return terminalModel.getParameters(); });
}

void EmptyTerminalProcessor::registerChainEvents()
{
    chainEvents.try_emplace (Id::terminalInput);
    chainEvents.at (Id::terminalInput).add<const char*, int> (
        Id::write,
        [this] (const jam::Identifier&, const char* bytes, int size)
        {
            addInput (bytes, size);
        });
    chainEvents.at (Id::terminalInput).add (Id::vBlank, [this] (const jam::Identifier&)
    {
        if (syncOutput->get().load (std::memory_order_relaxed) == 0)
            triggerAsyncUpdate();

#if JAM_USING_PROFILER
        if (auto* profiler { jam::Profiler::getInstance() }; profiler != nullptr)
            profiler->drain();
#endif

        setPendingInput();
    });
}

void EmptyTerminalProcessor::addInput (const char* bytes, int size)
{
    const auto numBytes { pendingInput.isEmpty() ? jam::Utilities::findMinimum (input.getFreeSpace(), size) : 0 };

    if (numBytes > 0)
    {
        input.write (bytes, static_cast<size_t> (numBytes));
        input.flush();
    }

    pendingInput.append (std::string_view { bytes + numBytes, static_cast<size_t> (size - numBytes) });
    setPendingInput();
}

void EmptyTerminalProcessor::setPendingInput()
{
    const auto numBytes { jam::Utilities::findMinimum (
        input.getFreeSpace(), static_cast<int> (pendingInput.size() - pendingInputOffset)) };

    if (numBytes > 0)
    {
        input.write (pendingInput.data() + pendingInputOffset, static_cast<size_t> (numBytes));
        input.flush();
        pendingInputOffset += static_cast<size_t> (numBytes);

        if (pendingInputOffset == pendingInput.size())
        {
            pendingInput.clear();
            pendingInputOffset = 0;
        }
    }

    device.requestProcess();
}

void EmptyTerminalProcessor::setOpenCommand (std::string_view command, std::string_view path)
{
    jam::String line;

    ShellIntegration::appendDirectoryCommand (line, jam::PropertyConvert::toString (terminalModel.getProperties().getProperty (Id::shell)), command, path, false);
    addInput (line.data(), static_cast<int> (line.size()));
}

void EmptyTerminalProcessor::setFinderReport (int status, std::string_view key, std::string_view selection)
{
    jam::MemoryOutputStream reply;
    jam::TerminalProcessor::setFinderReport (status, key, selection, reply);
    addInput (static_cast<const char*> (reply.getData()), static_cast<int> (reply.getDataSize()));
}

jam::String EmptyTerminalProcessor::getQuotedPaths (const jam::Strings& paths) const
{
    const auto shell { jam::PropertyConvert::toString (terminalModel.getProperties().getProperty (Id::shell)) };
    jam::String text;

    for (int index { 0 }; index < paths.size(); ++index)
    {
        if (text.isNotEmpty())
            jam::Codec::Utf8::appendEncoded (text, Chars::space);

        ShellIntegration::appendPath (text, shell, paths.getView (index));
    }

    return text;
}

bool EmptyTerminalProcessor::writePendingData()
{
    const auto hasImages { images.getNumReady() > 0 };

#if JAM_USING_PROFILER
    const jam::Profiler::Zone zone { Id::swapHistoryLines };
#endif
    return swap.writeFromRows (
               terminalBuffer,
               images,
               events,
                *terminalModel.getParameters().getRawValue (terminalTag, Id::heldLine),
                *terminalModel.getParameters().getRawValue (terminalTag, Id::heldImage))
                > 0
            or hasImages;
}

void EmptyTerminalProcessor::handleAsyncUpdate()
{
    const auto image { terminalModel.getParameters().load<int64_t> (terminalTag, Id::pendingClipboard) };

    if (writePendingData())
        device.requestProcess();

    terminalModel.storeValue (terminalTag, Id::clipboard, static_cast<int64_t> (image));
}

void EmptyTerminalProcessor::copyToClipboard (int64_t image)
{
    const auto heldImage { terminalModel.getParameters().getRawValue (terminalTag, Id::heldImage)
                               ->load (std::memory_order_seq_cst) };

    terminalModel.storeValue (
        terminalTag,
        Id::heldImage,
        static_cast<int64_t> (heldImage >= 0 ? jam::Utilities::findMinimum (heldImage, image) : image));

    swap.setImageData (image,
                       *terminalModel.getParameters().getRawValue (terminalTag, Id::firstImage),
                       *terminalModel.getParameters().getRawValue (terminalTag, Id::endImage),
                       *terminalModel.getParameters().getRawValue (terminalTag, Id::imageIndex),
                       [] (const void* data, size_t size, jam::ImageEncoding)
                       {
                           jam::SystemClipboard::copyTextToClipboard (std::string_view { static_cast<const char*> (data), size });
                       });

    terminalModel.storeValue (terminalTag, Id::heldImage, static_cast<int64_t> (heldImage));
}

int EmptyTerminalProcessor::getHistoryCapacity() const
{
    return jam::PropertyConvert::toInt (
        jam::Properties::getChildWithID (model.getProperties(), jam::PropertyValue { jam::String::toTag (Id::historyCapacity) })
            .getProperty (Id::value));
}

jam::TerminalWinsize EmptyTerminalProcessor::getWinsize() const
{
    return jam::TerminalWinsize::unpack (terminalModel.getParameters().load<int64_t> (terminalTag, Id::winsize));
}

void EmptyTerminalProcessor::prepare()
{
    EXPECT_MESSAGE_THREAD;

    static constexpr double virtualSampleRate { 48000.0 };

    device.stop();

    if (const auto winsize { getWinsize() }; winsize.isValid())
    {
        if (tty == nullptr)
        {
            const auto vblankMilliseconds { jam::RelativeTime::seconds (
                                                1.0 / jam::CpuGraphicsEngine::getRefreshRateHz())
                                                .to<std::chrono::duration<double, std::milli>>() };
            openTTY (vblankMilliseconds, winsize);

            if (tty != nullptr)
            {
                ttyResize.onWork = [this]
                {
                    tty->setWinsize (getWinsize());
                };
                ttyResize.open (device.getContext());
            }
        }

        if (tty != nullptr)
        {
            {
#if JAM_USING_PROFILER
                const jam::Profiler::Zone zone { Id::deviceOpen };
#endif
                device.open ({}, {}, virtualSampleRate, tty->getDefaultBufferSize());
            }
#if JAM_USING_PROFILER
            const jam::Profiler::Zone zone { Id::deviceStart };
#endif
            device.start (*this);
            device.requestProcess();
        }
    }
}

void EmptyTerminalProcessor::releaseResources()
{
    device.stop();
    cancelPendingUpdate();
    device.close();
}

void EmptyTerminalProcessor::audioDeviceIOCallbackWithContext (
    const float* const*,
    int,
    float* const*,
    int,
    int,
    const jam::AudioIODeviceCallbackContext&)
{
    process();
}

void EmptyTerminalProcessor::audioDeviceAboutToStart (jam::AudioIODevice&)
{
    {
#if JAM_USING_PROFILER
        const jam::Profiler::Zone zone { Id::queuesPrepare };
#endif
        input.prepare (virtualBlockSize);
        commands.prepare (virtualBlockSize);
        finderRequests.prepare (virtualBlockSize);
        gridEvents.prepare (virtualBlockSize);
        terminalProcessor.prepare (virtualBlockSize);
    }

    prepare (getWinsize(), getHistoryCapacity());
}

void EmptyTerminalProcessor::audioDeviceStopped() {}

#if JAM_USING_PROFILER
std::tuple<bool, jam::String, jam::File> EmptyTerminalProcessor::openProfilerTTY (double maximumPeriodMilliseconds, jam::TerminalWinsize winsize, const jam::File& directory)
{
    const auto profilerTable { getProfilerTable() };
    const auto program { jam::PropertyConvert::toString (profilerTable.getProperty (jam::Identifier::toType (Id::shell))) };
    const auto startDirectory { getManifestFile().getParentDirectory() };

    tty = createTTY (program, directory);
    const bool isOpen { tty->open (device.getContext(),
                                   maximumPeriodMilliseconds,
                                   winsize.toCellRect(),
                                   program,
                                   jam::PropertyConvert::toString (profilerTable.getProperty (jam::Identifier::toType (Id::args))),
                                   jam::Strings::getView (startDirectory.getFullPathName())) };
    return { isOpen, program, startDirectory };
}
#endif

std::tuple<bool, jam::String, jam::File> EmptyTerminalProcessor::openInteractiveTTY (double maximumPeriodMilliseconds, jam::TerminalWinsize winsize, const jam::File& directory)
{
    const auto shellTokens (jam::Strings::fromTokens (getShell(), true));
    const auto program { shellTokens.at (0).unquoted() };
    const auto arguments { shellTokens.joinIntoString (jam::String::charToString (Chars::space), 1) };
    const jam::URL cwd { processor.wrapperType == jam::AudioProcessor::WrapperType::standalone
                             ? jam::String {}
                             : jam::PropertyConvert::toString (terminalModel.getProperties().getProperty (Id::cwd)) };
    const auto startDirectory { cwd.isLocalFile() ? cwd.getLocalFile() : ShellIntegration::getStartDirectory() };

    const auto openShell { [this, maximumPeriodMilliseconds, winsize, &directory, &startDirectory] (
                               std::string_view shellProgram, std::string_view shellArguments) -> bool
    {
        tty = createTTY (shellProgram, directory);
        return tty->open (device.getContext(),
                          maximumPeriodMilliseconds,
                          winsize.toCellRect(),
                          shellProgram,
                          (jam::String { shellArguments } + jam::String::charToString (Chars::space)
                           + ShellIntegration::getShellArguments (shellProgram, directory))
                              .trim(),
                          jam::Strings::getView (startDirectory.getFullPathName()),
                          ShellIntegration::getShellEnvironment (shellProgram, directory));
    } };

    const bool isPrimaryOpen { openShell (program, arguments) };
#if JAM_WINDOWS
    const std::array<jam::String, 2> fallbackShells { Id::powershellProgram.toString(),
                                                      Id::commandPromptProgram.toString() };
#else
    const std::array<jam::String, 0> fallbackShells {};
#endif
    const auto fallbackShell { isPrimaryOpen
                                   ? fallbackShells.end()
                                   : std::find_if (fallbackShells.begin(),
                                                   fallbackShells.end(),
                                                   [&openShell] (const jam::String& shellName)
                                                   {
                                                       return openShell (shellName, {});
                                                   }) };
    const auto isFallbackOpen { fallbackShell != fallbackShells.end() };
    const auto runningShell { isFallbackOpen ? *fallbackShell : program };
    const auto missingShell { isFallbackOpen ? program : jam::String {} };

    terminalModel.storeValue (terminalTag, Id::shellNotFound, jam::Strings::getView (missingShell));
    return { isPrimaryOpen or isFallbackOpen, runningShell, startDirectory };
}

void EmptyTerminalProcessor::openTTY (double maximumPeriodMilliseconds, jam::TerminalWinsize winsize)
{
    const auto directory { jam::ParameterManager::getInstance()
                               ->getUserSettings()
                               .getParentDirectory()
                               .getParentDirectory()
                               .getChildFile (files::shellIntegrationDirectory.toString()) };
    ShellIntegration::addShellScripts (directory);

#if JAM_USING_PROFILER
    const jam::Profiler::Zone zone { Id::ttyOpen };
    const auto [isOpen, shell, startDirectory] { processor.wrapperType == jam::AudioProcessor::WrapperType::standalone
                                                     ? openProfilerTTY (maximumPeriodMilliseconds, winsize, directory)
                                                     : openInteractiveTTY (maximumPeriodMilliseconds, winsize, directory) };
#else
    const auto [isOpen, shell, startDirectory] { openInteractiveTTY (maximumPeriodMilliseconds, winsize, directory) };
#endif

    const auto startUrl { jam::URL { startDirectory }.toString (false) };
    terminalModel.storeValue (terminalTag, Id::cwd, jam::Strings::getView (startUrl));
    terminalModel.storeValue (terminalTag, Id::shell, jam::Strings::getView (shell));

    if (not isOpen)
    {
        terminalModel.storeValue (terminalTag, Id::shellExited, 1);
        tty.reset();
    }
}

#if JAM_USING_PROFILER
jam::Properties EmptyTerminalProcessor::getProfilerTable() const
{
    jam::File manifestFile;

    if (processor.wrapperType == jam::AudioProcessor::WrapperType::standalone)
        manifestFile = getManifestFile();
    else
        dynamic_cast<const jam::ENAXClientExtensions&> (processor).applyRule (
            Id::manifestFile,
            [] (jam::File&)
            {
            },
            manifestFile);

    if (const auto document { jam::ConfigDocument::parse (
            jam::String { manifestFile.loadFileAsString() }, jam::String { manifestFile.getFullPathName() }) };
        document != nullptr)
        return document->getProperties (Id::manifest)
            .getChildWithName (jam::Identifier::toType (Id::profiler));
    return {};
}
#endif

jam::String EmptyTerminalProcessor::getShell() const
{
#if JAM_USING_PROFILER
    return jam::PropertyConvert::toString (
        getProfilerTable().getProperty (jam::Identifier::toType (Id::shell), jam::PropertyValue { getDefaultShell() }));
#else
    return jam::ParameterManager::getInstance()->getDefaultValueForSettings (
        jam::String::toTag (Id::shell), getDefaultShell());
#endif
}

void EmptyTerminalProcessor::prepare (jam::TerminalWinsize winsize, int historyCapacity)
{
    handleUpdateNow();
    terminalProcessor.setWinsize (winsize, terminalBuffer);
    handleUpdateNow();

    const auto blocksPerVblank { jam::Utilities::findMaximum (
        1,
        static_cast<int> (std::ceil (device.getCurrentSampleRate() / virtualBlockSize
                                     / jam::CpuGraphicsEngine::getRefreshRateHz()))) };

    {
#if JAM_USING_PROFILER
        const jam::Profiler::Zone zone { Id::bufferPrepare };
#endif
        {
#if JAM_USING_PROFILER
            const jam::Profiler::Zone rowsZone { Id::rowsPrepare };
#endif
            terminalBuffer.prepare (
                winsize.cols, winsize.rows, blocksPerVblank * transitRows + winsize.rows);
        }
        {
#if JAM_USING_PROFILER
            const jam::Profiler::Zone swapZone { Id::swapPrepare };
#endif
            swap.prepare (terminalBuffer.getNumBytes(), terminalBuffer.getNumRowBytes());
        }
        {
#if JAM_USING_PROFILER
            const jam::Profiler::Zone resetZone { Id::processorReset };
#endif
            terminalProcessor.reset (terminalBuffer, images, winsize, events);
        }
        swap.setCapacity (historyCapacity, events);
        handleUpdateNow();
    }

    ttyResize.submit();
}

void EmptyTerminalProcessor::process() noexcept
{
    if (jam::Utilities::exactlyEqual (bypass.load(), 0.0f))
    {
        tty->write (input);

        const auto backgroundColour { static_cast<uint32_t> (
            background->get().load (std::memory_order_relaxed)) };
        const auto triggerDrainIfReady { [this] () noexcept
        {
            if (syncOutput->get().load (std::memory_order_relaxed) == 0
                and (terminalBuffer.getNumReadyRows() > 0 or images.getNumReady() > 0))
                triggerAsyncUpdate();
        } };

        while (terminalProcessor.process (*tty,
                                          terminalBuffer,
                                          swap,
                                          images,
                                          liveSlots,
                                          backgroundColour,
                                          events))
        {
            triggerDrainIfReady();
        }

        triggerDrainIfReady();
    }
}

void EmptyTerminalProcessor::clearHistory()
{
    EXPECT_MESSAGE_THREAD;

    device.stop();
    handleUpdateNow();
    terminalProcessor.clear (terminalBuffer);
    terminalModel.getProperties().removeChild (
        terminalModel.getProperties().getChildWithName (jam::Identifier::toType (Id::prompts)), nullptr);
    prepare();
}

std::shared_ptr<const jam::GitDocument> EmptyTerminalProcessor::getGitDocument() const
{
    const jam::ScopedReadLock readLock { gitLock };
    return gitDocument;
}

void EmptyTerminalProcessor::setGitDocument (std::shared_ptr<const jam::GitDocument> newDocument)
{
    {
        const jam::ScopedWriteLock writeLock { gitLock };
        gitDocument = std::move (newDocument);
    }

    terminalModel.storeValue (
        terminalTag,
        Id::numGitUpdates,
        terminalModel.getParameters().load<int> (terminalTag, Id::numGitUpdates) + 1);
}

void EmptyTerminalProcessor::addGitStatusJob (const jam::File& directory)
{
    gitPool.addJob ([this, directory]
    {
        setGitDocument (jam::GitDocument::parseStatus (directory));
    });
}

static jam::File getFrecencyFile()
{
    return jam::File::getUserCacheDirectory (Id::cacheName.toStringView()).getChildFile (Id::frecency.toStringView());
}

static jam::Properties getFrecencyTree (const jam::File& frecencyFile)
{
    if (frecencyFile.existsAsFile())
    {
        jam::FileInputStream input { frecencyFile };

        if (input.openedOk())
        {
            const auto loaded { jam::Properties::readFromStream (input) };

            if (loaded.isValid())
                return loaded;
        }
    }

    return {};
}

static void ageFrecencyEntries (jam::Properties& frecencyTree)
{
    static constexpr double maxAge { 10000.0 };
    static constexpr double agedTarget { 9000.0 };
    static constexpr double minRank { 1.0 };

    double totalRank { 0.0 };

    for (int index { 0 }; index < frecencyTree.getNumChildren(); ++index)
        totalRank += jam::PropertyConvert::toDouble (frecencyTree.getChild (index).getProperty (Id::value));

    if (totalRank > maxAge)
    {
        const double scale { agedTarget / totalRank };

        for (int index { frecencyTree.getNumChildren() - 1 }; index >= 0; --index)
        {
            auto child { frecencyTree.getChild (index) };
            const double newRank { jam::PropertyConvert::toDouble (child.getProperty (Id::value)) * scale };

            if (newRank < minRank)
                frecencyTree.removeChild (index, nullptr);
            else
                child.setProperty (Id::value, newRank, nullptr);
        }
    }
}

static void addFrecencyEntry (const jam::File& directory)
{
    static constexpr int64_t msPerSecond { 1000 };

    const auto frecencyFile { getFrecencyFile() };
    auto frecencyTree { getFrecencyTree (frecencyFile) };

    if (not frecencyTree.isValid())
        frecencyTree = jam::Properties { Id::frecency };

    jam::Properties entry;

    for (int index { 0 }; index < frecencyTree.getNumChildren(); ++index)
    {
        const auto candidate { frecencyTree.getChild (index) };

        if (jam::File { jam::PropertyConvert::toString (candidate.getProperty (Id::path)) } == directory)
        {
            entry = candidate;
            break;
        }
    }

    if (not entry.isValid())
    {
        entry = jam::Properties { Id::entry };
        entry.setProperty (Id::path, directory.getFullPathName(), nullptr);
        frecencyTree.appendChild (entry, nullptr);
    }

    entry.setProperty (Id::value, jam::PropertyConvert::toDouble (entry.getProperty (Id::value)) + 1.0, nullptr);
    entry.setProperty (Id::lastVisited, jam::Time::currentTimeMillis() / msPerSecond, nullptr);
    ageFrecencyEntries (frecencyTree);

    jam::MemoryBlock block;
    jam::MemoryOutputStream stream { block, false };
    frecencyTree.writeToStream (stream);
    frecencyFile.getParentDirectory().createDirectory();
    frecencyFile.replaceWithData (block);
}

static bool isFrecencyPathMatch (const jam::File& candidate, std::string_view path, const jam::Strings& tokens)
{
    const auto lowerPath { jam::String { path }.toLowerCase() };
    const std::string_view lowerPathView { lowerPath };
    size_t searchOffset { 0 };
    bool allMatched { true };

    for (int tokenIndex { 0 }; tokenIndex < tokens.size() and allMatched; ++tokenIndex)
    {
        const auto tokenView { tokens.getView (tokenIndex) };
        const size_t found { lowerPathView.find (tokenView, searchOffset) };

        if (found != std::string_view::npos)
            searchOffset = found + tokenView.size();
        else
            allMatched = false;
    }

    if (allMatched)
    {
        const auto lastToken { tokens.getView (tokens.size() - 1) };
        const auto lowerName { candidate.getFileName().toLowerCase() };
        return std::string_view { lowerName }.find (lastToken) != std::string_view::npos;
    }

    return false;
}

static double getFrecencyScore (const jam::Properties& entry, int64_t nowSeconds)
{
    static constexpr int64_t minAgeSeconds { 0 };
    static constexpr int64_t secondsPerHour { 3600 };
    static constexpr int64_t secondsPerDay { 86400 };
    static constexpr int64_t secondsPerWeek { 604800 };
    static constexpr double hourMultiplier { 4.0 };
    static constexpr double dayMultiplier { 2.0 };
    static constexpr double weekMultiplier { 0.5 };
    static constexpr double olderMultiplier { 0.25 };

    const double rank { jam::PropertyConvert::toDouble (entry.getProperty (Id::value)) };
    const int64_t lastVisited { jam::PropertyConvert::toInt64 (entry.getProperty (Id::lastVisited)) };
    const int64_t ageSeconds { jam::findMaximum (minAgeSeconds, nowSeconds - lastVisited) };
    const double multiplier { ageSeconds <= secondsPerHour
                                  ? hourMultiplier
                                  : (ageSeconds <= secondsPerDay
                                         ? dayMultiplier
                                         : (ageSeconds <= secondsPerWeek ? weekMultiplier : olderMultiplier)) };
    return rank * multiplier;
}

static jam::Properties getOrCreatePrompt (jam::Properties& prompts, int64_t promptId)
{
    for (int index { prompts.getNumChildren() - 1 }; index >= 0; --index)
    {
        const auto candidate { prompts.getChild (index) };

        if (jam::PropertyConvert::toInt64 (candidate.getProperty (Id::prompt)) == promptId)
            return candidate;
    }

    jam::Properties prompt { Id::prompt };
    prompts.appendChild (prompt, nullptr);
    return prompt;
}

void EmptyTerminalProcessor::setGitWatcher (const jam::File& directory)
{
    const jam::File topLevel { jam::GitConfig::getTopLevelDirectory (directory) };
    const jam::File gitDirectory { jam::GitDocument::getGitDirectory (topLevel) };
    const bool isRepo { gitDirectory.isDirectory() };

    if (isRepo and topLevel != watchedWorkTree)
    {
        watchedWorkTree = topLevel;
        gitWatcher = std::make_unique<jam::FileWatcher>();
        gitWatcher->addListener (this);
        gitWatcher->addFolder (topLevel);
        gitWatcher->addFolder (gitDirectory);
    }
    else if (not isRepo)
    {
        gitWatcher.reset();
        watchedWorkTree = jam::File {};
    }
}

void EmptyTerminalProcessor::setCurrentDirectory (const jam::File& directory, bool isFrecencyEnabled)
{
    EXPECT_MESSAGE_THREAD;

    if (directory.isDirectory())
    {
        watchedDirectory = directory;
        setGitWatcher (directory);

        if (isFrecencyEnabled)
            addFrecencyEntry (directory);

        addGitStatusJob (directory);
    }
}

jam::File EmptyTerminalProcessor::getFrecencyMatch (std::string_view query, const jam::File& currentDirectory) const
{
    static constexpr int64_t msPerSecond { 1000 };
    static constexpr std::string_view whitespaceDelimiters { " \t" };

    jam::Strings tokens;

    for (const auto& token : jam::Strings::fromTokens (query, whitespaceDelimiters, {}))
        if (token.isNotEmpty())
            tokens.add (token.toLowerCase());

    if (tokens.size() > 0)
    {
        const auto frecencyTree { getFrecencyTree (getFrecencyFile()) };

        if (frecencyTree.isValid())
        {
            const int64_t nowSeconds { jam::Time::currentTimeMillis() / msPerSecond };
            std::vector<std::pair<double, jam::File>> matches;

            for (int index { 0 }; index < frecencyTree.getNumChildren(); ++index)
            {
                const auto child { frecencyTree.getChild (index) };
                const auto path { jam::PropertyConvert::toString (child.getProperty (Id::path)) };

                if (path.isNotEmpty())
                {
                    const jam::File candidate { path };

                    if (candidate != currentDirectory and isFrecencyPathMatch (candidate, path, tokens))
                        matches.emplace_back (getFrecencyScore (child, nowSeconds), candidate);
                }
            }

            std::sort (matches.begin(),
                       matches.end(),
                       [] (const std::pair<double, jam::File>& left, const std::pair<double, jam::File>& right)
                       {
                           const auto& [leftScore, leftFile] { left };
                           const auto& [rightScore, rightFile] { right };
                           jam::ignoreUnused (leftFile, rightFile);
                           return leftScore > rightScore;
                       });

            for (const auto& [score, candidate] : matches)
            {
                jam::ignoreUnused (score);

                if (candidate.isDirectory())
                    return candidate;
            }
        }
    }

    return {};
}

void EmptyTerminalProcessor::fileChanged (const jam::File&, jam::FileWatcher::Event)
{
    if (watchedDirectory.isDirectory())
        addGitStatusJob (watchedDirectory);
}

void EmptyTerminalProcessor::setPromptGit (jam::Properties& prompt, const jam::File& directory)
{
    const auto document { getGitDocument() };
    const auto* root { document != nullptr ? document->getRoot() : nullptr };
    const auto* workTreeText { root != nullptr ? root->get<jam::String> (Id::workTree) : nullptr };
    const bool inWorkTree { workTreeText != nullptr
                            and workTreeText->isNotEmpty()
                            and (directory == jam::File { *workTreeText } or directory.isAChildOf (jam::File { *workTreeText })) };

    if (inWorkTree)
    {
        const int numStaged { root->get<int> (Id::numStaged, 0) };
        const int numModified { root->get<int> (Id::numModified, 0) };
        const int numUntracked { root->get<int> (Id::numUntracked, 0) };
        const int numConflicted { root->get<int> (Id::numConflicted, 0) };

        prompt.setProperty (Id::branch, root->get<jam::String> (Id::branch, jam::String {}), nullptr);
        prompt.setProperty (Id::numAhead, root->get<int> (Id::numAhead, 0), nullptr);
        prompt.setProperty (Id::numBehind, root->get<int> (Id::numBehind, 0), nullptr);
        prompt.setProperty (Id::numModified, numStaged + numModified + numUntracked + numConflicted, nullptr);
        prompt.setProperty (Id::gitState, root->get<jam::String> (Id::gitState, jam::String {}), nullptr);
    }
    else
    {
        prompt.removeProperty (Id::branch, nullptr);
        prompt.removeProperty (Id::numAhead, nullptr);
        prompt.removeProperty (Id::numBehind, nullptr);
        prompt.removeProperty (Id::numModified, nullptr);
        prompt.removeProperty (Id::gitState, nullptr);
    }
}

void EmptyTerminalProcessor::setPromptSnapshot()
{
    EXPECT_MESSAGE_THREAD;

    static constexpr int defaultHistoryCapacity { 10000 };

    const auto& parameters { terminalModel.getParameters() };
    const int64_t promptId { parameters.load<int> (terminalTag, Id::numPrompts) };

    if (promptId > 0)
    {
        const auto cwdText { parameters.getText (terminalTag, Id::cwd) };
        const jam::File directory { ShellIntegration::isFileUri (cwdText) ? ShellIntegration::getLocalFile (cwdText) : jam::File { cwdText } };
        auto prompts { terminalModel.getProperties().getOrCreateChildWithName (jam::Identifier::toType (Id::prompts), nullptr) };
        auto prompt { getOrCreatePrompt (prompts, promptId) };

        prompt.setProperty (Id::prompt, promptId, nullptr);
        prompt.setProperty (Id::cwd, directory.getFullPathName(), nullptr);
        prompt.setProperty (Id::exitStatus, parameters.load<int> (terminalTag, Id::exitStatus), nullptr);
        prompt.setProperty (Id::commandDurationMs, parameters.load<int64_t> (terminalTag, Id::commandDurationMs), nullptr);
        setPromptGit (prompt, directory);

        const int capacity { jam::ParameterManager::getInstance()->getDefaultValueForSettings (jam::String::toTag (Id::historyCapacity), jam::String { defaultHistoryCapacity }).getIntValue() };

        while (prompts.getNumChildren() > capacity)
            prompts.removeChild (0, nullptr);
    }
}

void EmptyTerminalProcessor::setActivePromptGit()
{
    EXPECT_MESSAGE_THREAD;

    const auto prompts { terminalModel.getProperties().getChildWithName (jam::Identifier::toType (Id::prompts)) };

    if (prompts.isValid() and prompts.getNumChildren() > 0)
    {
        auto lastPrompt { prompts.getChild (prompts.getNumChildren() - 1) };
        setPromptGit (lastPrompt, jam::File { jam::PropertyConvert::toString (lastPrompt.getProperty (Id::cwd)) });
    }
}
