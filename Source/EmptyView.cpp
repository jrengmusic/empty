#include "EmptyView.h"
#include "EmptyStyle.h"
#include "ShellIntegration.h"

static std::optional<int> getActiveGridLine (const jam::TextEditor& editor, const jam::Properties& lists)
{
    const auto gridStart { jam::PropertyConvert::toInt64 (lists.getProperty (Id::activeGridStart)) };

    if (lists.getNumChildren() > 0 and editor.hasGridLine (gridStart))
        return editor.getGridLine (gridStart);

    return std::nullopt;
}

static char32_t getLinkLabel (std::string_view name, const jam::HashSet<char32_t>& used)
{
    static constexpr std::string_view allLetters { "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ" };

    const auto source { jam::String { name } + allLetters };

    for (std::string_view remaining { source }; not remaining.empty();)
    {
        const auto [character, numBytes] { jam::Codec::Utf8::getDecoded (remaining) };

        if (jam::UnicodeProperty::isLetter (character) and character <= Chars::lowerZ and not used.contains (character)) return character;

        remaining.remove_prefix (numBytes);
    }

    return Chars::nullCharacter;
}

static int getLinkLabelColumn (const jam::AttributedString& cells, jam::Range<int> run, std::string_view name, char32_t label)
{
    const auto nameLength { static_cast<int> (jam::Codec::Utf8::getCodepointCount (name)) };
    const auto nameStart { jam::findMaximum (run.getStart(), run.getEnd() - nameLength) };

    for (int column { nameStart }; column < run.getEnd(); ++column)
        if (cells.getCodepoint (column) == label) return column;

    return run.getStart();
}

template <typename Callback>
static bool applyToLinkLabels (const jam::TextEditor& editor, const jam::Properties& lists, Callback&& callback)
{
    const auto page { jam::PropertyConvert::toInt (lists.getProperty (Id::page)) };
    int linkPage { 0 };
    jam::HashSet<char32_t> used;

    if (const auto line { getActiveGridLine (editor, lists) }; line.has_value())
    {
        const auto& cells { editor.getCells (*line) };
        const auto& links { cells.getLinks() };

        for (const auto& [run, ordinal] : cells.getLinkRuns())
        {
            const auto& link { links.at (ordinal) };
            const auto fileName { jam::URL { std::string_view { link.uri } }.getFileName() };
            const auto name { fileName.isNotEmpty() ? fileName : link.uri };
            auto label { getLinkLabel (name, used) };

            if (label == Chars::nullCharacter and not used.empty())
            {
                ++linkPage;
                used.clear();
                label = getLinkLabel (name, used);
            }

            if (label != Chars::nullCharacter)
                used.insert (label);

            if (label != Chars::nullCharacter and linkPage == page and callback (jam::Point<int> { getLinkLabelColumn (cells, run, name, label), *line }, label)) return true;
        }
    }

    return false;
}

static void setViewToList (jam::TextEditor& editor, const jam::Properties& lists)
{
    if (const auto line { getActiveGridLine (editor, lists) }; line.has_value())
        editor.setViewToBounds (editor.getCellBounds (*line, 0));
}

static void setActiveGridStart (jam::Properties lists, int direction)
{
    const auto target { lists.getChild (lists.indexOf (lists.getChildWithProperty (Id::value, lists.getProperty (Id::activeGridStart))) + direction) };

    if (target.isValid())
        lists.setProperty (Id::activeGridStart, target.getProperty (Id::value), nullptr);
}

static bool setOpenKey (jam::TextEditor& editor, jam::Properties lists, const jam::KeyPress& key)
{
    const auto isModified { key.getModifiers().isCtrlDown() or key.getModifiers().isCommandDown() };
    const auto isPageKey { not isModified and key.getKeyCode() == jam::KeyPress::tabKey };
    jam::Point<int> cell;
    const auto isLabel { not isPageKey and not isModified and applyToLinkLabels (editor, lists, [&cell, character = key.getTextCharacter()] (jam::Point<int> link, char32_t label)
    {
        cell = link;
        return label == character;
    }) };

    if (isPageKey)
    {
        lists.setProperty (Id::page, jam::PropertyValue { jam::PropertyConvert::toInt (lists.getProperty (Id::page)) + 1 }, nullptr);

        if (not applyToLinkLabels (editor, lists, [] (jam::Point<int>, char32_t) { return true; }))
            lists.setProperty (Id::page, jam::PropertyValue { 0 }, nullptr);

        editor.repaint();
    }

    if (isLabel)
    {
        editor.setModeToDefault();
        editor.setLink (cell);
    }

    return isPageKey or isLabel;
}

static void paintOpenMode (jam::Graphics& g, const jam::TextEditor& editor, const jam::Properties& lists)
{
    if (const auto line { getActiveGridLine (editor, lists) }; line.has_value())
        editor.paintLineHighlight (g, *line);

    g.setFont (editor.getStyle().getMonoBoldFont());

    applyToLinkLabels (editor, lists, [&editor, &g] (jam::Point<int> cell, char32_t label)
    {
        const auto bounds { editor.getCellBounds (cell.y, cell.x) };

        g.setColour (editor.findColour (jam::TextEditor::linkLabelBackgroundColourId));
        g.fillRect (bounds);
        g.setColour (editor.findColour (jam::TextEditor::linkLabelTextColourId));
        g.drawText (jam::String::charToString (label), bounds, jam::Justification::centred, false);

        return false;
    });
}

EmptyView::EmptyView (jam::AudioModel& newModel,
                  jam::PluginEditorLayout& newLayout,
                  jam::AudioProcessor& processorToConnectTo)
    : jam::PluginEditor (processorToConnectTo, newModel, newLayout)
    , messageOverlay (newModel.getOrCreateComponentState (jam::String::toTag (Id::message)), [this] { return styleManager->getDefaultStyle().getMonoFont(); })
{
    registerTerminalEvents();
    registerFinderEvents();
    initialise (layout.getOrCreateSettings());
    addCommands();
    root.addChildComponent (messageOverlay);
    root.addKeyListener (this);
    setScaling();

    registry->callbacks.get (jam::String::toTag (Id::message), root);
    getTerminalState().setProperty (Id::markdownFile, jam::String {}, nullptr);
}

EmptyView::~EmptyView()
{
    root.removeKeyListener (this);
#if JAM_USING_PROFILER
    editorDelete.emplace (Id::editorDelete);
#endif
}

void EmptyView::resized()
{
    setRootBounds();

    if (isTimerRunning() or not isResizing())
    {
        setResizing (true);
        startTimer (coalesceWindowTimeMs);
    }

    const auto zoom { jam::PropertyConvert::toFloat (getTerminalState().getProperty (Id::zoom)) };
    view->setBounds (jam::ViewEditor::getViewBounds (model, getLocalBounds(), zoom));
    view->setTransform (jam::AffineTransform::scale (zoom));
    messageOverlay.setBounds (getLocalBounds());

    for (const auto& ephemeral : ephemerals)
        if (ephemeral->getParentComponent() == std::addressof (root))
            ephemeral->setBounds (getLocalBounds());
}

void EmptyView::styleSheetChanged()
{
    jam::PluginEditor::styleSheetChanged();
    getTerminalState().setProperty (Id::background, jam::PropertyValue { static_cast<int64_t> (root.findColour (map::ColourId::resizableWindowBackgroundColourId).getARGB()) }, nullptr);
}

void EmptyView::setAppearance()
{
    jam::ViewManager::setAppearance (view.get(), ephemeralStyles, model.getAppearance());
    jam::PluginEditor::setAppearance();
}

bool EmptyView::isInterestedInFileDrag (const jam::Strings& files)
{
    for (int index { 0 }; index < files.size(); ++index)
        if (ShellIntegration::hasControlByte (files.getView (index))) return false;

    return true;
}

void EmptyView::filesDropped (const jam::Strings& files, int, int)
{
    const auto text { getTerminalProcessor().getQuotedPaths (files) };

    applyToTextEditors ([&text] (jam::TextEditor& editor)
    {
        editor.setMode (map::EditorMode::terminal);
        editor.setPaste (text);
    });
}

void EmptyView::parentHierarchyChanged()
{
    jam::PluginEditor::parentHierarchyChanged();

    if (isShowing() and jam::PropertyConvert::toBool (getTerminalState().getProperty (Id::focus)))
        root.grabKeyboardFocus();
}

bool EmptyView::keyPressed (const jam::KeyPress& key, jam::Component*)
{
    auto markdownState { getOrCreateMarkdownState() };

    return commandManager->invokeKey (key, markdownState, false) or markdownState.hasProperty (Id::mode);
}

void EmptyView::resizeStart()
{
    stopTimer();
    setResizing (true);
}

void EmptyView::resizeEnd()
{
    stopTimer();
    setResizing (false);

    auto terminal { getTerminalState() };

    getEmptyProcessor().applyRule (Id::size, [this] (jam::Properties& tree)
    {
        tree.setProperty (Id::width, getWidth(), nullptr);
        tree.setProperty (Id::height, getHeight(), nullptr);
    }, terminal);
}

void EmptyView::setResizing (bool newIsResizing)
{
    applyToTextEditors ([this, newIsResizing] (jam::TextEditor& editor)
    {
        model.getOrCreateComponentProperty (jam::Strings::getView (editor.getComponentID()), Id::isResizing).setValue (newIsResizing);
    });
}

bool EmptyView::isResizing() const
{
    bool isAnyResizing { false };

    applyToTextEditors ([&isAnyResizing] (jam::TextEditor& editor)
    {
        isAnyResizing = isAnyResizing or jam::PropertyConvert::toBool (editor.getProperties().getProperty (Id::isResizing));
    });

    return isAnyResizing;
}

void EmptyView::timerCallback()
{
    resizeEnd();
}

void EmptyView::propertyChanged (jam::Properties& tree, const jam::Identifier& property)
{
    if (tree.hasType (jam::Identifier::toType (Id::terminal)) and terminalEvents.contains (property))
        terminalEvents.get (property, tree);

    if (tree.hasType (jam::Identifier::toType (Id::finder)) and finderEvents.contains (property))
        finderEvents.get (property, tree);

    if (tree.hasType (jam::Identifier::toType (Id::gridStarts)) and property == Id::activeGridStart)
    {
        applyToTextEditors ([&tree] (jam::TextEditor& editor)
        {
            if (editor.getMode() == map::EditorMode::open)
            {
                tree.setProperty (Id::page, jam::PropertyValue { 0 }, nullptr);
                setViewToList (editor, tree);
                editor.repaint();
            }
        });
    }

    jam::PluginEditor::propertyChanged (tree, property);
}

void EmptyView::childAdded (jam::Properties& parent, jam::Properties& child)
{
    jam::ignoreUnused (child);

    if (parent == getImagesState())
        addImagePreview (parent);
}

void EmptyView::childRemoved (jam::Properties& parent, jam::Properties& child, int index)
{
    jam::ignoreUnused (child, index);

    if (parent == getImagesState() and parent.getNumChildren() == 0)
        imagePreview.reset();
}

void EmptyView::propertiesRedirected (jam::Properties& tree)
{
    imagePreview.reset();
    jam::PluginEditor::propertiesRedirected (tree);

    if (const auto imagesState { getImagesState() }; imagesState.isValid() and imagesState.getNumChildren() > 0)
        addImagePreview (imagesState);
}

void EmptyView::registerTerminalEvents()
{
    terminalEvents.add (Id::numCommands, [this] (const jam::Identifier&, const jam::Properties&)
    {
        getTerminalProcessor().applyCommands ([this] (const jam::Identifier& name) { invokeCommand (name); });
    });

    terminalEvents.add (Id::numFinderRequests, [this] (const jam::Identifier&, const jam::Properties&)
    {
        getTerminalProcessor().applyFinderRequests ([this] (std::string_view request) { setFinderRequest (request, {}); });
    });

    for (const auto& id : { Id::numGridEvents, Id::firstLine })
        terminalEvents.add (id, [this] (const jam::Identifier&, const jam::Properties&) { getTerminalProcessor().setGridEvents(); });

    terminalEvents.add (Id::clipboard, [this] (const jam::Identifier&, const jam::Properties& terminal)
    {
        getTerminalProcessor().copyToClipboard (jam::PropertyConvert::toInt64 (terminal.getProperty (Id::clipboard)));
    });

    for (const auto& id : { Id::numGitUpdates, Id::cwd })
        terminalEvents.add (id, [this] (const jam::Identifier&, const jam::Properties&)
        {
            applyToTextEditors ([] (jam::TextEditor& editor) { editor.setLayout(); });
        });

    terminalEvents.add (Id::shellExited, [this] (const jam::Identifier&, const jam::Properties& terminal)
    {
        if (jam::PropertyConvert::toBool (terminal.getProperty (Id::shellExited)))
        {
            messageOverlay.showMessage (Id::failShellExited);
            commandManager->invokeDirectly (jam::StandardCommandIDs::quit, true);
        }
    });

    terminalEvents.add (Id::shellNotFound, [this] (const jam::Identifier&, const jam::Properties& terminal)
    {
        const auto program { jam::PropertyConvert::toString (terminal.getProperty (Id::shellNotFound)) };

        if (program.isNotEmpty())
            messageOverlay.showMessage (Id::failShellNotFound + program);
    });

    terminalEvents.add (Id::zoom, [this] (const jam::Identifier&, const jam::Properties& terminal)
    {
        setZoom (jam::PropertyConvert::toFloat (terminal.getProperty (Id::zoom)));
        resized();
    });

    terminalEvents.add (Id::width, [this] (const jam::Identifier&, const jam::Properties& terminal)
    {
        setSize (jam::PropertyConvert::toInt (terminal.getProperty (Id::width)), getHeight());
    });

    terminalEvents.add (Id::height, [this] (const jam::Identifier&, const jam::Properties& terminal)
    {
        setSize (getWidth(), jam::PropertyConvert::toInt (terminal.getProperty (Id::height)));
    });

    terminalEvents.add (Id::markdownFile, [this] (const jam::Identifier&, const jam::Properties& terminal)
    {
        dismissFinder();

        const auto path { jam::PropertyConvert::toString (terminal.getProperty (Id::markdownFile)) };
        const auto hadFocus { root.hasKeyboardFocus (true) };

        jam::dismissAllActiveMenus();

        if (path.isNotEmpty())
        {
            documentLoader.loadMarkdown (jam::File { path }, styleManager->getDefaultStyle().getWidthClass (jam::StyleSheet::getStyleSheet()), jam::DocumentLoader::wholeFile);
        }
        else
        {
            clearEphemerals();
            getOrCreateMarkdownState().removeProperty (Id::mode, nullptr);

            if (hadFocus)
                root.grabKeyboardFocus();
        }
    });

    terminalEvents.add (Id::focus, [this] (const jam::Identifier&, const jam::Properties& terminal)
    {
        if (jam::PropertyConvert::toBool (terminal.getProperty (Id::focus)))
        {
            if (isShowing())
                root.grabKeyboardFocus();
        }
        else
        {
            root.giveAwayKeyboardFocus();

            if (jam::PropertyConvert::toString (terminal.getProperty (Id::finderDirectory)).isNotEmpty())
                jam::dismissAllActiveMenus();
        }
    });

    terminalEvents.add (Id::finderDirectory, [this] (const jam::Identifier&, const jam::Properties& terminal)
    {
        const auto path { jam::PropertyConvert::toString (terminal.getProperty (Id::finderDirectory)) };
        jam::dismissAllActiveMenus();
        clearEphemerals();

        if (path.isNotEmpty())
        {
            addFinder (jam::File { path });
        }
        else
        {
            if (isShowing() and jam::PropertyConvert::toBool (terminal.getProperty (Id::focus)))
                root.grabKeyboardFocus();
        }
    });

    sinks.add (Id::open.toStringView(), [this] (const std::string_view&, const jam::Properties& finder)
    {
        if (jam::PropertyConvert::toInt (finder.getProperty (Id::mode)) == static_cast<int> (map::EditorMode::fuzzy))
        {
            auto paths (jam::Strings::fromLines (jam::PropertyConvert::toString (finder.getProperty (Id::selection))));
            paths.removeEmptyStrings();

            if (isInterestedInFileDrag (paths))
                filesDropped (paths, 0, 0);
        }
        else
        {
            const auto file { jam::File { jam::PropertyConvert::toString (getTerminalState().getProperty (Id::finderDirectory)) }.getChildFile (jam::Strings::fromLines (jam::PropertyConvert::toString (finder.getProperty (Id::selection))).getView (0)) };

            getTerminalState().setProperty (Id::url, jam::URL { file }.toString (false), nullptr);
            getTerminalState().setProperty (Id::finderDirectory, jam::String {}, nullptr);
            openFile();
        }
    });

    terminalEvents.add (Id::numPrompts, [this] (const jam::Identifier&, const jam::Properties& terminal)
    {
        applyToTextEditors ([] (jam::TextEditor& editor) { editor.setLayout(); });

#if JAM_USING_PROFILER
        if (jam::PropertyConvert::toInt (terminal.getProperty (Id::numPrompts)) == 1)
        {
            root.repaint();

            if (auto* peer { root.getPeer() }; peer != nullptr)
                peer->performAnyPendingRepaintsNow();

            getEmptyProcessor().applyRule (Id::promptPainted, [this] { commandManager->invokeDirectly (jam::StandardCommandIDs::quit, true); });
        }
#else
        jam::ignoreUnused (terminal);
#endif
    });

    terminalEvents.add (Id::isRecording, [this] (const jam::Identifier&, const jam::Properties&)
    {
        applyToTextEditors ([] (jam::TextEditor& editor) { editor.setLayout(); });
    });
}

void EmptyView::registerFinderEvents()
{
    finderEvents.add (Id::status, [] (const jam::Identifier&, const jam::Properties& finder)
    {
        if (finder.hasProperty (Id::status) and jam::PropertyConvert::toInt (finder.getProperty (Id::status)) != jam::FinderComponent::runningStatus)
            jam::dismissAllActiveMenus();
    });

    finderEvents.add (Id::numFinderSnapshots, [this] (const jam::Identifier&, const jam::Properties&)
    {
        setFinderMenu();
    });
}

void EmptyView::initialiseTheme (const jam::Properties& settings)
{
    styleManager.create (jam::ResourceFetchers { BinaryData::fetcher }, settings);
    jam::StyleManager::setAppearance (styleManager->getDefaultStyle(), model.getAppearance());
}

void EmptyView::initialiseRegistry()
{
    jam::Registry::Registration registration;

    registerButtons (registration);
    registerViewComponents (registration);

    registry.create (registration);
    registerCallbacks();
}

static void setNavigationButtons (jam::Selector* selector)
{
    auto* registry { jam::Registry::getInstance() };
    EXPECT (registry != nullptr);

    selector->setNavigationButtons (jam::Registry::toButton (registry->make.get (Id::up)),
                                    jam::Registry::toButton (registry->make.get (Id::down)));
}

static void addAppearanceItemList (jam::Selector* selector)
{
    selector->addItemList (map::Appearance::getInstance()->get());
}

static void addUIScaleItemList (jam::Selector* selector)
{
    selector->addItemList (map::UIScaleMap::getInstance()->get());
}

static void setEncoders (jam::TextEditor* editor)
{
    jam::TerminalProcessor::setEncoders (*editor);
}

static void setDecoders (jam::ImagePreviewComponent* preview)
{
    jam::TerminalProcessor::setDecoders (*preview);
}

void EmptyView::registerButtons (jam::Registry::Registration& registration)
{
    registration.buttons = [] (jam::Registry& registry)
    {
        registry.registerComponent<jam::ButtonSVG> (jam::Strings::getView (Id::button));
        registry.registerComponent<jam::ButtonSVG> (jam::Strings::getView (Id::up),
                                                    jam::Strings { BinaryData::getString (files::upNormal),
                                                                   BinaryData::getString (files::upOver),
                                                                   BinaryData::getString (files::upDown),
                                                                   "",
                                                                   "",
                                                                   "",
                                                                   "",
                                                                   "" });
        registry.registerComponent<jam::ButtonSVG> (jam::Strings::getView (Id::down),
                                                    jam::Strings { BinaryData::getString (files::downNormal),
                                                                   BinaryData::getString (files::downOver),
                                                                   BinaryData::getString (files::downDown),
                                                                   "",
                                                                   "",
                                                                   "",
                                                                   "",
                                                                   "" });
    };

    registration.config = [] (jam::Registry& registry)
    {
        registry.registerConfig<jam::Selector, &setNavigationButtons> (Id::selector);
    };
}

void EmptyView::registerViewComponents (jam::Registry::Registration& registration)
{
    registration.components = [] (jam::Registry& registry)
    {
        registry.registerComponent<jam::Label> (jam::Strings::getView (Id::label));
        registry.registerComponent<jam::Selector> (jam::Strings::getView (Id::selector));
        registry.registerComponent<jam::TextEditor> (jam::Strings::getView (Id::textEditor));
        registry.registerComponent<jam::ImagePreviewComponent> (jam::Strings::getView (Id::imagePreviewComponent));
        registry.registerComponent<jam::TextEditor> (jam::Strings::getView (Id::markdown));

        registry.registerConfig<jam::Selector, &addAppearanceItemList> (Id::selector, jam::Identifier::toType (Id::appearance));
        registry.registerConfig<jam::Selector, &addUIScaleItemList> (Id::selector, jam::Identifier::toType (Id::UIScale));
        registry.registerConfig<jam::TextEditor, &setEncoders> (Id::textEditor);
        registry.registerConfig<jam::ImagePreviewComponent, &setDecoders> (Id::imagePreviewComponent);
    };

    registration.events = [] (jam::Registry& registry)
    {
        registry.bindEvent.add (
            Id::textEditor,
            [] (const jam::String&, jam::Component* component, jam::ViewManager::Events* chainEvents, std::string_view eventName, std::string_view)
            {
                auto* textEditor { static_cast<jam::TextEditor*> (component) };

                textEditor->bindToEvents (chainEvents->at (jam::Identifier { eventName }));
            });
    };

    registration.styles = [] (jam::Registry& registry)
    {
        registry.registerStyle<jam::StyleTerminal> (jam::Strings::getView (Id::textEditor));
        registry.registerStyle<jam::StyleMarkdown> (jam::Strings::getView (Id::markdown));
    };

    registration.makeContent = [this] (jam::Registry& registry)
    {
        registry.makeContent.add (
            Id::settings,
            [this] (const jam::String&, jam::Properties&)
            {
                return jam::ViewSettings::create (model.getProperties(), *jam::HtmlDocument::getOrCreate (files::settingsLayout), jam::PluginHostType {}.getHostScale());
            });
    };
}

EmptyView& EmptyView::getEmptyView (jam::Component& component)
{
    return static_cast<EmptyView&> (static_cast<Root&> (component).editor);
}

void EmptyView::registerCallbacks()
{
    registry->callbacks.add (jam::String::toTag (Id::UIScale),
                             [] (const jam::String&, jam::Component& component)
                             {
                                 getEmptyView (component).resized();
                             });

    registry->callbacks.add (finderCommandId->get (map::FinderCommandId::openFile),
                             [] (const jam::String&, jam::Component& component)
                             {
                                 getEmptyView (component).openFile();
                             });

    registry->callbacks.add (commandId->get (map::CommandId::markdown),
                             [] (const jam::String&, jam::Component& component)
                             {
                                 auto& editor { getEmptyView (component) };
                                 const auto url { editor.getUrl() };

                                 if (url.isLocalFile())
                                     editor.getTerminalState().setProperty (Id::markdownFile, url.getLocalFile().getFullPathName(), nullptr);
                             });

    registry->callbacks.add (finderCommandId->get (map::FinderCommandId::dismiss),
                             [] (const jam::String&, jam::Component& component)
                             {
                                 auto& editor { getEmptyView (component) };

                                 if (jam::PropertyConvert::toString (editor.getTerminalState().getProperty (Id::markdownFile)).isNotEmpty())
                                     editor.getTerminalState().setProperty (Id::markdownFile, jam::String {}, nullptr);
                                 else
                                     editor.commandManager->invokeDirectly (jam::StandardCommandIDs::quit, true);
                             });

    for (const auto& [command, direction] : { std::pair { map::CommandId::zoomIn, 1.0f }, std::pair { map::CommandId::zoomOut, -1.0f } })
    {
        registry->callbacks.add (commandId->get (command),
                                 [direction = direction] (const jam::String&, jam::Component& component)
                                 {
                                     auto& editor { getEmptyView (component) };

                                     editor.setZoom (jam::PropertyConvert::toFloat (editor.getTerminalState().getProperty (Id::zoom)) + direction * jam::PropertyConvert::toFloat (editor.styleManager->getDefaultStyle().getDisplayStyle (Id::zoomStep, {})));
                                 });
    }

    registry->callbacks.add (commandId->get (map::CommandId::zoomReset),
                             [] (const jam::String&, jam::Component& component)
                             {
                                 getEmptyView (component).setZoom (1.0f);
                             });

    registry->callbacks.add (jam::String::toTag (Id::message),
                             [] (const jam::String&, jam::Component& component)
                             {
                                 auto& editor { getEmptyView (component) };
                                 const auto errors { jam::String { editor.model.getOrCreateComponentProperty (jam::String::toTag (Id::message), Id::value).toString() } };

                                 if (errors.isNotEmpty())
                                     editor.messageOverlay.showMessage (errors);
                             });

    registry->callbacks.add (jam::String::toTag (Id::historyCapacity),
                             [] (const jam::String&, jam::Component& component)
                             {
                                 auto& editor { getEmptyView (component) };

                                 jam::MessageBox::historyCleared (&editor);
                                 editor.clearHistory();
                             });

    registry->callbacks.add (commandId->get (map::CommandId::open),
                             [] (const jam::String&, jam::Component& component)
                             {
                                 getEmptyView (component).applyToTextEditors ([] (jam::TextEditor& editor)
                                 {
                                     editor.setMode (map::EditorMode::open);
                                 });
                             });

    registry->callbacks.add (commandId->get (map::CommandId::listDown),
                             [] (const jam::String&, jam::Component& component)
                             {
                                 static constexpr int nextEntry { 1 };
                                 setActiveGridStart (getEmptyView (component).getGridStarts(), nextEntry);
                             });

    registry->callbacks.add (commandId->get (map::CommandId::listUp),
                             [] (const jam::String&, jam::Component& component)
                             {
                                 static constexpr int previousEntry { -1 };
                                 setActiveGridStart (getEmptyView (component).getGridStarts(), previousEntry);
                             });

    registry->callbacks.add (commandId->get (map::CommandId::finder),
                             [] (const jam::String&, jam::Component& component)
                             {
                                 getEmptyView (component).setFinderRequest ({}, jam::Strings::getView (Id::open.toString()));
                             });
}

static jam::String getActiveCommandLine (const jam::TextEditor& editor, int cursorLine)
{
    int promptLine { cursorLine };

    while (promptLine > 0 and editor.getLine (promptLine).get<bool> (Id::isWrapped, false))
        --promptLine;

    int endPromptLine { cursorLine };

    while (endPromptLine + 1 < editor.getNumLines() and editor.getLine (endPromptLine + 1).get<bool> (Id::isWrapped, false))
        ++endPromptLine;

    if (editor.getLine (promptLine).get<int64_t> (Id::prompt, jam::ReflowDocument::noPrompt) > 0)
    {
        const int commandStart { jam::findMaximum (0, editor.getLine (promptLine).get<int> (Id::commandStart, 0)) };
        const auto& firstCells { editor.getCells (promptLine) };
        jam::String commandLine { jam::ReflowDocument::getText (firstCells, { jam::findMinimum (commandStart, firstCells.size()), firstCells.size() }) };

        for (int row { promptLine + 1 }; row <= endPromptLine; ++row)
        {
            const auto& rowCells { editor.getCells (row) };
            commandLine += jam::ReflowDocument::getText (rowCells, { 0, rowCells.size() });
        }

        return commandLine;
    }

    return {};
}

static jam::File getDirectDirectoryTarget (std::string_view queryView, const jam::File& currentDirectory)
{
    static constexpr std::string_view homePrefix { "~/" };
    static constexpr std::string_view homeBackslashPrefix { "~\\" };
    static constexpr std::string_view homeOnly { "~" };

    if (queryView.compare (homeOnly) == 0)
        return jam::File::getUserHomeDirectory();

    const bool isHomeForward { queryView.size() >= homePrefix.size() and queryView.substr (0, homePrefix.size()).compare (homePrefix) == 0 };
    const bool isHomeBackslash { queryView.size() >= homeBackslashPrefix.size() and queryView.substr (0, homeBackslashPrefix.size()).compare (homeBackslashPrefix) == 0 };

    if (isHomeForward or isHomeBackslash)
        return jam::File::getUserHomeDirectory().getChildFile (queryView.substr (homePrefix.size()));

    return currentDirectory.getChildFile (queryView);
}

static jam::File getDirectoryTarget (std::string_view queryView,
                                     const jam::File& currentDirectory,
                                     std::string_view shell,
                                     std::string_view directoryCommand,
                                     bool frecencyEnabled,
                                     const EmptyTerminalProcessor& terminalProcessor)
{
    static constexpr std::string_view homePrefix { "~/" };
    static constexpr std::string_view homeBackslashPrefix { "~\\" };
    static constexpr std::string_view homeOnly { "~" };

    const auto directTarget { getDirectDirectoryTarget (queryView, currentDirectory) };

    if (directTarget.isDirectory() and ShellIntegration::hasSilentDirectorySwitch (shell, directoryCommand))
        return directTarget;

    if (not directTarget.isDirectory() and frecencyEnabled)
    {
        const bool isHome { queryView.compare (homeOnly) == 0 };
        const bool isHomeRelative { (queryView.size() >= homePrefix.size() and queryView.substr (0, homePrefix.size()).compare (homePrefix) == 0)
                                    or (queryView.size() >= homeBackslashPrefix.size() and queryView.substr (0, homeBackslashPrefix.size()).compare (homeBackslashPrefix) == 0) };
        const bool isWindowsDrive { queryView.size() >= 2
                                      and std::isalpha (static_cast<unsigned char> (queryView.front())) != 0
                                      and queryView.at (1) == ':' };
        const bool isFrecencyEligible { not isHome
                                          and not isHomeRelative
                                          and queryView.front() != '/'
                                          and queryView.front() != '\\'
                                          and queryView.front() != '.'
                                          and not isWindowsDrive };

        if (isFrecencyEligible)
            return terminalProcessor.getFrecencyMatch (queryView, currentDirectory);
    }

    return {};
}

static jam::String getDirectorySwitchBytes (const jam::TextEditor& editor,
                                            const jam::Properties& terminal,
                                            const jam::StyleSheet& defaultStyle,
                                            const EmptyTerminalProcessor& terminalProcessor)
{
    static constexpr std::string_view shellMetacharacters { ";&|$`<>\n\r*?[]()\"'" };
    static constexpr std::string_view previousDir { "-" };

    const bool frecencyEnabled { jam::PropertyConvert::toBool (editor.getStyle().getDisplayStyle (Id::frecency, jam::PropertyValue { true })) };
    const auto cursor { jam::Cell::Point::unpack (jam::PropertyConvert::toInt (terminal.getProperty (Id::cursor))) };
    const int cursorLine { editor.getTerminalCell (cursor).y };

    if (cursorLine >= 0 and cursorLine < editor.getNumLines())
    {
        const auto trimmed { getActiveCommandLine (editor, cursorLine).trim() };
        const auto configuredCommand { jam::PropertyConvert::toString (defaultStyle.getConfig (jam::Identifier::toType (Id::openWith)).getProperty (jam::Identifier::toType (Id::directory), jam::PropertyValue { Id::cd.toString() })) };
        const jam::String directoryCommand { configuredCommand.isNotEmpty() ? configuredCommand : Id::cd.toString() };
        const std::string_view trimmedView { trimmed };
        const std::string_view commandView { directoryCommand };

        if (trimmedView.size() > commandView.size()
            and trimmedView.substr (0, commandView.size()).compare (commandView) == 0
            and (trimmedView.at (commandView.size()) == ' ' or trimmedView.at (commandView.size()) == '\t'))
        {
            const auto query { jam::String { trimmedView.substr (commandView.size()) }.trim() };
            const std::string_view queryView { query };

            if (not queryView.empty()
                and queryView.compare (previousDir) != 0
                and queryView.find_first_of (shellMetacharacters) == std::string_view::npos)
            {
                const auto shell { jam::PropertyConvert::toString (terminal.getProperty (Id::shell)) };
                const jam::File currentDirectory { ShellIntegration::getLocalFile (jam::PropertyConvert::toString (terminal.getProperty (Id::cwd))) };
                const auto target { getDirectoryTarget (queryView, currentDirectory, shell, directoryCommand, frecencyEnabled, terminalProcessor) };

                if (target.isDirectory() and not ShellIntegration::hasControlByte (target.getFullPathName()))
                {
                    jam::String bytes;
                    ShellIntegration::appendDirectoryCommand (bytes, shell, directoryCommand, target.getFullPathName(), true);
                    return bytes;
                }
            }
        }
    }

    return {};
}

void EmptyView::initialiseView()
{
    auto& terminalProcessor { getTerminalProcessor() };
    const auto terminal { getTerminalState() };
    const auto zoom { jam::PropertyConvert::toFloat (terminal.getProperty (Id::zoom)) };
    const auto viewBounds { jam::ViewEditor::getViewBounds (model, { jam::PropertyConvert::toInt (terminal.getProperty (Id::width)), jam::PropertyConvert::toInt (terminal.getProperty (Id::height)) }, zoom) };

    view = jam::ViewEditor::create<jam::MarkdownDocument> (model, terminalProcessor.userInterfaceGetters, terminalProcessor.chainEvents, files::viewLayout, viewBounds.getWidth(), viewBounds.getHeight());
    root.addAndMakeVisible (*view);
    applyToTextEditors ([this, &terminalProcessor] (jam::TextEditor& editor)
    {
        EmptyStyle::registerStyle (editor.getStyle(), terminalProcessor);
        editor.bindToTerminal (terminalProcessor.terminalGetters);
        editor.setKeyBytes ([this, &editor, &terminalProcessor] (const jam::KeyPress& key, const jam::Properties& terminal) -> jam::String
        {
            const bool frecencyEnabled { jam::PropertyConvert::toBool (editor.getStyle().getDisplayStyle (Id::frecency, jam::PropertyValue { true })) };

            if ((frecencyEnabled or ShellIntegration::isShellIntegrated())
                and key.getKeyCode() == jam::KeyPress::returnKey
                and not key.getModifiers().isAnyModifierKeyDown()
                and not jam::PropertyConvert::toBool (terminal.getProperty (Id::isRecording))
                and not jam::PropertyConvert::toBool (terminal.getProperty (Id::alternateScreen))
                and jam::PropertyConvert::toInt (terminal.getProperty (Id::numPrompts)) > 0)
            {
                const auto bytes { getDirectorySwitchBytes (editor, terminal, styleManager->getDefaultStyle(), terminalProcessor) };

                if (bytes.isNotEmpty())
                    return bytes;
            }

            return jam::TerminalKeyboard::map (key,
                                               jam::PropertyConvert::toBool (terminal.getProperty (Id::applicationCursor)),
                                               jam::PropertyConvert::toInt (terminal.getProperty (Id::keyboardFlags)));
        });
    });
    if (const auto imagesState { getImagesState() }; imagesState.isValid() and imagesState.getNumChildren() > 0)
        addImagePreview (imagesState);
    registerOpenMode();
}

void EmptyView::registerOpenMode()
{
    applyToTextEditors ([this] (jam::TextEditor& editor)
    {
        editor.setModeColour (map::EditorMode::open, jam::TextEditorStatusBar::openColourId);
        editor.registerMode (map::EditorMode::open,
                             [this] (jam::TextEditor& target, const jam::KeyPress& key)
                             {
                                 auto terminal { getTerminalState() };

                                 if (not setOpenKey (target, getGridStarts(), key))
                                     commandManager->invokeKey (key, terminal, false);

                                 return true;
                             },
                             {},
                             true,
                             false,
                             [this] (jam::TextEditor& target)
                             {
                                 getGridStarts().setProperty (Id::page, jam::PropertyValue { 0 }, nullptr);
                                 setViewToList (target, getGridStarts());
                             },
                             [this] (jam::Graphics& g, const jam::TextEditor& target)
                             {
                                 paintOpenMode (g, target, getGridStarts());
                             });
    });
}

jam::Properties EmptyView::getGridStarts() const
{
    return getTerminalState().getChildWithName (jam::Identifier::toType (Id::gridStarts));
}

jam::Array<jam::CommandID> EmptyView::getAllCommands() const
{
    jam::Array<jam::CommandID> commands;
    jam::CommandManager::addCommands (commands, *commandId);
    jam::CommandManager::addCommands (commands, *matrixCommandId);
    jam::CommandManager::addCommands (commands, *finderCommandId);
    return commands;
}

jam::CommandInfo EmptyView::getCommandInfo (jam::CommandID commandID) const
{
    const auto name { commandId->get().contains (commandID) ? commandId->get (commandID)
                      : matrixCommandId->get().contains (commandID) ? matrixCommandId->get (commandID)
                                                                    : finderCommandId->get (commandID) };
    jam::CommandInfo result { commandID };
    jam::CommandManager::setInfo (result, jam::Strings::getView (name.toString()));
    return result;
}

void EmptyView::setScaling()
{
    const auto terminal { getTerminalState() };
    setResizable (true, false);
    setSize (jam::PropertyConvert::toInt (terminal.getProperty (Id::width)), jam::PropertyConvert::toInt (terminal.getProperty (Id::height)));
}

void EmptyView::setZoom (float newZoom)
{
    static constexpr float minimumZoom { 0.25f };
    static constexpr float maximumZoom { 4.0f };

    getTerminalState().setProperty (Id::zoom, jam::PropertyValue { static_cast<double> (jam::clip (newZoom, minimumZoom, maximumZoom)) }, nullptr);
}

void EmptyView::addCommands()
{
    auto defaultKeys { jam::TextEditor::getDefaultKeys() };
    auto configKeys { styleManager->getDefaultStyle().getConfig (jam::Identifier::toType (Id::keys)) };

    if (jam::PluginHostType().isEND())
    {
        configKeys = configKeys.createCopy();
        jam::CommandManager::removeLayer (defaultKeys, Id::prefix);
        jam::CommandManager::removeLayer (configKeys, Id::prefix);
    }

    view->applyFunctionRecursively ([this] (jam::Component* child)
    {
        commandManager->registerAllCommandsForTarget (dynamic_cast<jam::CommandTarget*> (child));
    });

    commandManager->registerAllCommandsForTarget (this);
    commandManager->setKeyPresses (defaultKeys, configKeys, *editorMode);
    setWantsKeyboardFocus (true);
}

void EmptyView::fileChanged (const jam::File& file, jam::FileWatcher::Event event)
{
    jam::PluginEditor::fileChanged (file, event);
    addCommands();
}

jam::CommandTarget* EmptyView::getNextCommandTarget()
{
    return findParentComponentOfClass<jam::CommandTarget>();
}

bool EmptyView::perform (const InvocationInfo& info)
{
    const auto nameText { commandManager->getNameOfCommand (info.commandID) };
    const auto name { jam::Strings::getView (nameText) };
    const auto isPerformed { registry->callbacks.contains (name) };

    if (isPerformed)
        registry->callbacks.get (name, root);

    return isPerformed;
}

EmptyProcessor& EmptyView::getEmptyProcessor() const
{
    return static_cast<EmptyProcessor&> (model.processor);
}

EmptyTerminalProcessor& EmptyView::getTerminalProcessor() const
{
    return getEmptyProcessor().getTerminalProcessor();
}

jam::Properties EmptyView::getTerminalState() const
{
    return model.getProperties().getChildWithName (jam::Identifier::toType (Id::terminal));
}

jam::Properties EmptyView::getImagesState() const
{
    return model.getProperties().getChildWithName (jam::Identifier::toType (Id::view))
                                .getChildWithProperty (Id::id, jam::PropertyValue { jam::String::toTag (Id::images) });
}

void EmptyView::addImagePreview (const jam::Properties& imagesState)
{
    if (imagePreview == nullptr)
    {
        const auto type { jam::Strings::getView (Id::imagePreviewComponent.toString()) };
        imagePreview = registry->make.get (type);
        jam::ViewManager::setConfig (registry.get(), imagePreview.get(), type, {});

        auto* preview { static_cast<jam::ImagePreviewComponent*> (imagePreview.get()) };
        preview->bindToTerminal (getTerminalProcessor().terminalGetters);
        applyToTextEditors ([preview] (jam::TextEditor& editor) { preview->bindTo (&editor); });
        preview->bindToImages (imagesState);
    }
}

jam::Properties EmptyView::getOrCreateMarkdownState() const
{
    return model.getOrCreateComponentState (jam::String::toTag (Id::markdown));
}

jam::Properties EmptyView::getOrCreateFinderState() const
{
    return getTerminalProcessor().getModel().getProperties().getOrCreateChildWithName (jam::Identifier::toType (Id::finder), nullptr);
}

void EmptyView::clearHistory()
{
    getTerminalProcessor().clearHistory();
}

jam::String EmptyView::getOpenCommand (const jam::File& file) const
{
    const auto table { styleManager->getDefaultStyle().getConfig (jam::Identifier::toType (Id::openWith)) };
    const auto extension { file.getFileExtension() };
    const auto key { file.isDirectory() ? jam::Identifier::toType (Id::directory)
                                        : jam::Identifier::toType (jam::Identifier { extension.isEmpty() ? file.getFileName() : extension }) };

    return jam::PropertyConvert::toString (table.getProperty (key, table.getProperty (jam::Identifier::toType (Id::any))));
}

void EmptyView::openFile()
{
    const auto url { getUrl() };

    if (url.isLocalFile())
        openFile (url.getLocalFile(), getTerminalState());
    else
        url.launchInDefaultBrowser();
}

void EmptyView::openFile (const jam::File& file, const jam::Properties& terminal)
{
    const auto& path { file.getFullPathName() };
    const auto value { getOpenCommand (file) };
    const auto* command { value.isEmpty() ? nullptr : commandManager->getCommandForName (jam::Identifier { value }) };
    const auto isBusy { jam::PropertyConvert::toBool (terminal.getProperty (Id::isRecording)) or jam::PropertyConvert::toBool (terminal.getProperty (Id::alternateScreen)) };

    if (file.exists())
    {
        if (command != nullptr) commandManager->invokeDirectly (command->commandID, false);
        else if (value.isEmpty() or isBusy or ShellIntegration::hasControlByte (path)) file.startAsProcess();
        else
        {
            applyToTextEditors ([] (jam::TextEditor& editor) { editor.setMode (map::EditorMode::terminal); });
            getTerminalProcessor().setOpenCommand (value, path);
        }
    }
    else
    {
        messageOverlay.showMessage (Id::failNoOpenFile + file.getFileName().quoted (Chars::singleQuote));
    }
}

jam::URL EmptyView::getUrl() const
{
    return jam::URL { jam::PropertyConvert::toString (getTerminalState().getProperty (Id::url)) };
}

void EmptyView::addMarkdown (jam::DocumentLoader::Job& job)
{
    static constexpr int firstFocusOrder { 1 };

    if (job.file == jam::File { jam::PropertyConvert::toString (getTerminalState().getProperty (Id::markdownFile)) })
    {
        if (not job.documents.isEmpty())
        {
            const auto hadFocus { root.hasKeyboardFocus (true) };
            const auto markdownType { Id::markdown.toString() };

            clearEphemerals();

            auto* markdown { static_cast<jam::TextEditor*> (jam::ViewManager::addComponent (ephemerals,
                                                                                            ephemeralStyles,
                                                                                            jam::Registry::getInstance(),
                                                                                            jam::Strings::getView (markdownType),
                                                                                            std::string_view {},
                                                                                            jam::Strings::getView (markdownType),
                                                                                            std::string_view {},
                                                                                            std::string_view {},
                                                                                            model.getAppearance(),
                                                                                            jam::Strings::getView (markdownType))) };

            root.addAndMakeVisible (markdown);
            markdown->getProperties().setProperty (Id::page, true, nullptr);
            markdown->setBounds (getLocalBounds());
            markdown->setDocuments (std::move (job.documents));
            markdown->setWantsKeyboardFocus (true);
            markdown->setExplicitFocusOrder (firstFocusOrder);
            markdown->toFront (hadFocus);
            messageOverlay.toFront (false);
            getOrCreateMarkdownState().setProperty (Id::mode, static_cast<int> (map::EditorMode::panel), nullptr);
        }
        else
        {
            getTerminalState().setProperty (Id::markdownFile, jam::String {}, nullptr);

            if (job.result.failed())
                messageOverlay.showMessage (jam::Strings::getView (job.result.getErrorMessage()));
            else
                messageOverlay.showMessage (Id::failNoOpenFile + job.file.getFileName().quoted (Chars::singleQuote));
        }
    }
}

void EmptyView::clearEphemerals()
{
    ephemerals.clear();
    ephemeralStyles.clear();
}

void EmptyView::addFinder (const jam::File& directory)
{
    auto finderState { getOrCreateFinderState() };
    finderState.setProperty (Id::directory, directory.getFullPathName(), nullptr);
    finderState.setProperty (Id::mode, static_cast<int> (map::EditorMode::fuzzy), nullptr);
    finderState.setProperty (Id::defaultMode, static_cast<int> (map::EditorMode::finder), nullptr);

    jam::HashMap<int, jam::Identifier> focusedPanes {
        { map::EditorMode::finder, jam::Identifier::toType (Id::parent) },
        { map::EditorMode::fuzzy, jam::Identifier::toType (Id::search) }
    };

    auto& finderStyle { *ephemeralStyles.add (jam::ViewManager::getStyle (jam::Registry::getInstance(), jam::Strings::getView (Id::textEditor.toString()), model.getAppearance())) };
    auto& previewStyle { *ephemeralStyles.add (jam::ViewManager::getStyle (jam::Registry::getInstance(), jam::Strings::getView (Id::markdown.toString()), model.getAppearance())) };
    jam::ViewManager::addComponent (ephemerals,
                                    ephemeralStyles,
                                    jam::Registry::getInstance(),
                                    std::make_unique<jam::FinderComponent> (getTerminalProcessor().getModel(), finderIndex, std::move (focusedPanes), finderStyle, previewStyle),
                                    jam::Strings::getView (Id::finder.toString()),
                                    std::string_view {},
                                    std::string_view {},
                                    std::string_view {},
                                    std::string_view {},
                                    model.getAppearance(),
                                    jam::String::toTag (Id::finder));

    setFinderMenu();
}

void EmptyView::setFinderMenu()
{
    const auto finderState { getOrCreateFinderState() };
    const jam::File directory { jam::PropertyConvert::toString (finderState.getProperty (Id::directory)) };

    if (finderIndex.findLine (directory) != jam::ListDocument::absentLine)
    {
        for (const auto& ephemeral : ephemerals)
        {
            if (auto* finder { dynamic_cast<jam::FinderComponent*> (ephemeral.get()) }; finder != nullptr and not finder->isShowing())
                showMenu (*finder);
        }
    }
}

void EmptyView::showMenu (jam::FinderComponent& finder)
{
    static constexpr int itemResultID { 1 };
    jam::Rectangle<int> caret;
    applyToTextEditors ([&caret] (jam::TextEditor& editor)
    {
        const auto bounds { editor.getCaretBounds() };
        caret = { editor.localPointToGlobal (bounds.getTopLeft()), editor.localPointToGlobal (bounds.getBottomRight()) };
    });

    EXPECT (not caret.isEmpty());
    const auto& theme { styleManager->getDefaultStyle() };
    const auto padding { theme.getWindowStyle<int> (Id::padding) };
    const auto menuBorder { theme.getMetric<int> (Id::popupMenuBorderSize) };
    const auto screen { root.getScreenBounds().reduced (menuBorder) };
    const auto menuWidth { jam::findMinimum (root.getWidth() - 2 * padding, screen.getWidth() - jam::PopupMenuWindow::displayEdgeMargin) };
    const auto available { jam::findMaximum (caret.getY() - screen.getY(), screen.getBottom() - caret.getBottom()) };
    const auto availableHeight { jam::findMinimum (available, screen.getHeight() - jam::PopupMenuWindow::displayEdgeMargin) - 2 * menuBorder };
    const auto height { finder.getFinderHeight (jam::PropertyConvert::toInt (theme.getDisplayStyle (Id::finderRows, {})), availableHeight) };
    const auto target { screen.withSizeKeepingCentre (menuWidth, caret.getHeight()).withY (caret.getY()) };
    jam::PopupMenu menu;
    menu.addCustomItem (itemResultID, finder, menuWidth - 2 * menuBorder, height);
    jam::showWithOptionalCallback (menu,
                                   root,
                                   jam::PopupMenu::Options().withParentComponent (&root)
                                                             .withTargetScreenArea (target)
                                                             .withPreferredPopupDirection (jam::PopupMenu::PopupDirection::downwards),
                                   [this, finderUuid = finder.getUUID()] (int)
                                   {
                                       if (jam::Component::findByUUID (finderUuid) != nullptr)
                                           dismissFinder();
                                   });
    finder.grabKeyboardFocus();
}

void EmptyView::setFinderRequest (std::string_view arguments, std::string_view sink)
{
    auto terminal { getTerminalState() };
    auto finder { getOrCreateFinderState() };

    dismissFinder();
    terminal.setProperty (Id::markdownFile, jam::String {}, nullptr);

    for (const auto& [ordinal, id] : finderRequest->get())
    {
        if (const auto value { jam::TerminalProcessor::getArgumentValue (arguments, id.toStringView()) }; not value.empty())
            jam::TerminalProcessor::applyToDecodedText (value, [&finder, &id = id] (std::string_view decoded) { finder.setProperty (id, jam::Strings::fromView (decoded), nullptr); });
        else
            finder.removeProperty (id, nullptr);
    }

    finder.setProperty (Id::sink, jam::String { sink }, nullptr);
    const auto requestedDirectory { jam::PropertyConvert::toString (finder.getProperty (finderRequest->get (static_cast<int> (map::FinderRequest::directory)))) };

    terminal.setProperty (Id::finderDirectory, requestedDirectory.isNotEmpty() ? requestedDirectory : ShellIntegration::getLocalFile (jam::PropertyConvert::toString (terminal.getProperty (Id::cwd))).getFullPathName(), nullptr);
}

void EmptyView::dismissFinder()
{
    if (jam::PropertyConvert::toString (getTerminalState().getProperty (Id::finderDirectory)).isNotEmpty())
    {
        auto finder { getOrCreateFinderState() };

        if (jam::PropertyConvert::toInt (finder.getProperty (Id::status)) == jam::FinderComponent::runningStatus)
            finder.setProperty (Id::status, jam::FinderComponent::interruptStatus, nullptr);

        invokeSink (finder);
    }
}

void EmptyView::invokeSink (jam::Properties finder)
{
    const auto sink { jam::PropertyConvert::toString (finder.getProperty (Id::sink)) };

    EXPECT (sink.isEmpty() or sinks.contains (jam::Strings::getView (sink)));

    const auto status { jam::PropertyConvert::toInt (finder.getProperty (Id::status)) };

    if (status == jam::FinderComponent::okStatus)
    {
        if (const auto history { jam::PropertyConvert::toString (finder.getProperty (Id::history)) }; history.isNotEmpty())
            finderIndex.addHistory (jam::Strings::getView (history), jam::Strings::getView (jam::PropertyConvert::toString (finder.getProperty (Id::query))));

        const jam::File directory { jam::PropertyConvert::toString (getTerminalState().getProperty (Id::finderDirectory)) };
        const auto selection { jam::PropertyConvert::toString (finder.getProperty (Id::selection)) };
        finder.setProperty (Id::selection, finderIndex.getRelativePaths (jam::Strings::getView (selection), directory), nullptr);
    }

    if (sink.isEmpty())
        getTerminalProcessor().setFinderReport (status, jam::PropertyConvert::toString (finder.getProperty (Id::key)), jam::PropertyConvert::toString (finder.getProperty (Id::selection)));
    else if (status == jam::FinderComponent::okStatus)
        sinks.get (jam::Strings::getView (sink), finder);

    getTerminalState().setProperty (Id::finderDirectory, jam::String {}, nullptr);
}

void EmptyView::invokeCommand (const jam::Identifier& name)
{
    if (const auto* command { commandManager->getCommandForName (name) }; command != nullptr)
    {
        applyToTextEditors ([command] (jam::TextEditor& editor)
        {
            editor.invoke (jam::CommandTarget::InvocationInfo { command->commandID }, false);
        });
    }
}
