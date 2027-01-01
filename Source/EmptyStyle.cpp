#include "EmptyStyle.h"
#include "ShellIntegration.h"

static constexpr std::string_view homeSymbol { "~" };
static constexpr std::string_view folderPathMode { "folder" };
static constexpr std::string_view fullPathMode { "full" };
static constexpr std::string_view iconSpacing { "  " };
static constexpr std::string_view minutesSuffix { "m " };
static constexpr char secondsSuffix { 's' };
static constexpr int64_t defaultMinDurationMs { 2000 };
static constexpr int64_t msPerSecond { 1000 };
static constexpr int64_t secondsPerMinute { 60 };
static constexpr int64_t msPerTenthSecond { 100 };
static constexpr std::string_view rootSegmentName { "root" };
static constexpr std::string_view durationSegmentName { "duration" };
static constexpr std::string_view gitSegmentName { "git" };
static constexpr std::string_view frameBottomKey { "frameBottom" };
static constexpr std::string_view transientKey { "transient" };
static constexpr std::string_view defaultFrameTop { "\xe2\x95\xad\xe2\x94\x80" };
static constexpr std::string_view defaultFrameBottom { "\xe2\x95\xb0\xe2\x94\x80" };

static bool isRunningAsRoot() noexcept
{
#if JAM_WINDOWS
    return false;
#else
    return ::geteuid() == 0;
#endif
}

static jam::Properties getPromptSnapshot (const EmptyTerminalProcessor& terminalProcessor, int64_t promptId)
{
    if (promptId > 0)
    {
        const auto prompts { terminalProcessor.getModel().getProperties().getChildWithName (jam::Identifier::toType (Id::prompts)) };

        if (prompts.isValid())
        {
            for (int index { 0 }; index < prompts.getNumChildren(); ++index)
            {
                const auto child { prompts.getChild (index) };

                if (jam::PropertyConvert::toInt64 (child.getProperty (Id::prompt)) == promptId)
                    return child;
            }
        }
    }

    return {};
}

static bool isTransientCollapsed (const jam::StyleSheet& style, const EmptyTerminalProcessor& terminalProcessor, int64_t promptId)
{
    const bool transientEnabled { jam::PropertyConvert::toBool (style.getDisplayStyle (Id::transientPrompt, jam::PropertyValue { true })) };

    if (transientEnabled)
    {
        static const jam::Identifier terminalTag { jam::Identifier::toType (Id::terminal) };
        const auto& parameters { terminalProcessor.getModel().getParameters() };
        const int activePrompt { parameters.load<int> (terminalTag, Id::numPrompts) };
        const bool isRecording { parameters.load<int> (terminalTag, Id::isRecording) != 0 };
        return promptId < activePrompt or isRecording;
    }

    return false;
}

static jam::String getShortenedPath (const jam::String& displayPath)
{
    const auto parts (jam::Strings::fromTokens (displayPath, jam::File::separatorString, {}));
    jam::String shortened;

    if (displayPath.startsWithChar (jam::File::separatorChar))
        jam::String::appendByte (shortened, jam::File::separatorChar);

    for (int index { 0 }; index < parts.size(); ++index)
    {
        const auto part { parts.getView (index) };

        if (index > 0)
            jam::String::appendByte (shortened, jam::File::separatorChar);

        if (index + 1 < parts.size() and part.size() > 1 and part.compare (homeSymbol) != 0)
            jam::String::appendBytes (shortened, part.substr (0, part.front() == '.' and part.size() > 2 ? 2 : 1));
        else
            jam::String::appendBytes (shortened, part);
    }

    return shortened;
}

static jam::String getFormattedPath (const jam::File& cwd, std::string_view pathMode)
{
    const jam::File home { jam::File::getUserHomeDirectory() };

    if (cwd == home)
        return jam::String { homeSymbol };

    if (pathMode.compare (folderPathMode) == 0)
    {
        const auto name { cwd.getFileName() };
        return name.isNotEmpty() ? name : cwd.getFullPathName();
    }

    jam::String displayPath { cwd.isAChildOf (home)
                                  ? jam::String { homeSymbol } + jam::File::separatorChar + cwd.getRelativePathFrom (home)
                                  : cwd.getFullPathName() };

    if (pathMode.compare (fullPathMode) == 0)
        return displayPath;

    return getShortenedPath (displayPath);
}

static jam::String getFormattedDuration (int64_t durationMs)
{
    const int64_t totalSeconds { durationMs / msPerSecond };

    if (totalSeconds >= secondsPerMinute)
    {
        jam::String text { totalSeconds / secondsPerMinute };
        jam::String::appendBytes (text, minutesSuffix);
        jam::String::appendBytes (text, jam::String { totalSeconds % secondsPerMinute });
        jam::String::appendByte (text, secondsSuffix);
        return text;
    }

    const int64_t tenths { (durationMs % msPerSecond) / msPerTenthSecond };
    jam::String text { totalSeconds };
    jam::String::appendByte (text, '.');
    jam::String::appendBytes (text, jam::String { tenths });
    jam::String::appendByte (text, secondsSuffix);
    return text;
}

static int getPromptColourId (const jam::String& colourName, int fallbackId)
{
    const jam::SharedInstance<map::ColourId> colourIds { std::in_place };
    const jam::Identifier colourKey { jam::String::toWords (colourName) };

    if (colourIds->contains (colourKey))
        return colourIds->get (colourKey);

    return fallbackId;
}

static jam::String getPromptRowValue (const jam::Properties& promptConfig, std::string_view keyName, std::string_view fallback)
{
    const auto row { promptConfig.getChildWithName (jam::Identifier::toType (jam::Identifier { keyName })) };

    if (row.isValid())
    {
        const auto value { jam::PropertyConvert::toString (row.getProperty (Id::value)) };

        if (value.isNotEmpty())
            return value;
    }

    return jam::String { fallback };
}

static void addAttributedText (jam::AttributedString& target, std::string_view text, int colourId)
{
    if (not text.empty())
    {
        jam::AttributedChar attributes {};
        attributes.colourId = static_cast<uint16_t> (target.addColourId (colourId));
        target.append (text, attributes);
    }
}

static std::optional<std::pair<int, int>> getGitBadgeStyle (int status) noexcept
{
    static constexpr std::array<std::pair<int, std::pair<int, int>>, 5> styles { {
        { jam::GitDocument::statusAdded, { map::IconId::gitAdded, map::ColourId::promptGitCleanColourId } },
        { jam::GitDocument::statusModified, { map::IconId::gitModified, map::ColourId::promptGitDirtyColourId } },
        { jam::GitDocument::statusDeleted, { map::IconId::gitDeleted, map::ColourId::promptStatusErrorColourId } },
        { jam::GitDocument::statusUntracked, { map::IconId::gitUntracked, map::ColourId::promptGitAheadColourId } },
        { jam::GitDocument::statusConflicted, { map::IconId::gitConflicted, map::ColourId::promptStatusErrorColourId } }
    } };

    for (const auto& [code, pair] : styles)
        if (code == status)
            return pair;

    return std::nullopt;
}

static jam::AttributedString getPrefixText (const jam::StyleSheet& style, const jam::Properties& promptConfig, bool isCollapsed, int exitStatus)
{
    jam::AttributedString prefix;

    if (isCollapsed)
    {
        const auto row { promptConfig.getChildWithName (jam::Identifier::toType (jam::Identifier { transientKey })) };
        const int fallbackColour { exitStatus == 0 ? map::ColourId::promptStatusOkColourId : map::ColourId::promptStatusErrorColourId };
        const int colourId { row.isValid() ? getPromptColourId (jam::PropertyConvert::toString (row.getProperty (Id::colour)), fallbackColour) : fallbackColour };
        const auto icon { style.getIcon (map::IconId::promptTransient) };
        addAttributedText (prefix, icon.isNotEmpty() ? std::string_view { icon } : getPromptRowValue (promptConfig, transientKey, ">"), colourId);
    }
    else
    {
        const auto row { promptConfig.getChildWithName (jam::Identifier::toType (jam::Identifier { frameBottomKey })) };
        const int colourId { row.isValid() ? getPromptColourId (jam::PropertyConvert::toString (row.getProperty (Id::colour)), map::ColourId::promptFrameColourId) : map::ColourId::promptFrameColourId };
        addAttributedText (prefix, getPromptRowValue (promptConfig, frameBottomKey, defaultFrameBottom), colourId);
    }

    addAttributedText (prefix, " ", map::ColourId::promptFrameColourId);
    return prefix;
}

static void addPromptCounter (jam::AttributedString& target, std::string_view iconText, int count, int colourId)
{
    if (count > 0)
    {
        addAttributedText (target, " ", colourId);
        addAttributedText (target, iconText, colourId);
        addAttributedText (target, " ", colourId);
        addAttributedText (target, jam::String { count }, colourId);
    }
}

static void addPromptGitSegment (jam::AttributedString& target, const jam::StyleSheet& style, const jam::Properties& snapshot)
{
    const auto branch { jam::PropertyConvert::toString (snapshot.getProperty (Id::branch)) };

    if (branch.isNotEmpty())
    {
        if (target.size() > 0)
            addAttributedText (target, " ", map::ColourId::promptFrameColourId);

        addAttributedText (target, style.getIcon (map::IconId::gitBranch), map::ColourId::promptPathColourId);
        addAttributedText (target, " ", map::ColourId::promptPathColourId);
        addAttributedText (target, branch, map::ColourId::promptGitCleanColourId);

        addPromptCounter (target, style.getIcon (map::IconId::arrowUp), jam::PropertyConvert::toInt (snapshot.getProperty (Id::numAhead)), map::ColourId::promptGitAheadColourId);
        addPromptCounter (target, style.getIcon (map::IconId::arrowDown), jam::PropertyConvert::toInt (snapshot.getProperty (Id::numBehind)), map::ColourId::promptGitAheadColourId);
        addPromptCounter (target, style.getIcon (map::IconId::promptDirty), jam::PropertyConvert::toInt (snapshot.getProperty (Id::numModified)), map::ColourId::promptGitDirtyColourId);

        const auto gitState { jam::PropertyConvert::toString (snapshot.getProperty (Id::gitState)) };

        if (gitState.isNotEmpty())
        {
            addAttributedText (target, " ", map::ColourId::promptGitDirtyColourId);
            addAttributedText (target, gitState, map::ColourId::promptGitDirtyColourId);
        }
    }
}

static void addPromptPathSegment (jam::AttributedString& target, const jam::StyleSheet& style, const jam::File& cwd, int colourId)
{
    if (target.size() > 0)
        addAttributedText (target, " ", colourId);

    const jam::File home { jam::File::getUserHomeDirectory() };
    const auto homeIcon { style.getIcon (map::IconId::home) };

    if (cwd == home and homeIcon.isNotEmpty())
    {
        addAttributedText (target, homeIcon, map::ColourId::promptHomeColourId);
    }
    else
    {
        const auto folderIcon { style.getIcon (map::IconId::promptFolder) };

        if (folderIcon.isNotEmpty())
        {
            addAttributedText (target, folderIcon, map::ColourId::promptFolderColourId);
            addAttributedText (target, iconSpacing, map::ColourId::promptFolderColourId);
        }

        const auto pathMode { jam::PropertyConvert::toString (style.getDisplayStyle (Id::promptPath, jam::PropertyValue { jam::String { folderPathMode } })) };
        addAttributedText (target, getFormattedPath (cwd, pathMode), colourId);
    }
}

static const auto& getPromptSegmentFunctions()
{
    static const auto functions ([]
    {
        jam::Function::Map<jam::String, jam::Function::pointerCapacity, void (jam::AttributedString&, const jam::StyleSheet&, const jam::Properties&, int)> map;

        map.add (jam::String { rootSegmentName }, [] (const jam::String&, jam::AttributedString& target, const jam::StyleSheet& style, const jam::Properties&, int colourId)
        {
            if (isRunningAsRoot())
            {
                if (target.size() > 0)
                    addAttributedText (target, " ", colourId);

                addAttributedText (target, style.getIcon (map::IconId::root), colourId);
            }
        });
        map.add (jam::String { Id::path.toStringView() }, [] (const jam::String&, jam::AttributedString& target, const jam::StyleSheet& style, const jam::Properties& snapshot, int colourId)
        {
            addPromptPathSegment (target, style, jam::File { jam::PropertyConvert::toString (snapshot.getProperty (Id::cwd)) }, colourId);
        });
        map.add (jam::String { durationSegmentName }, [] (const jam::String&, jam::AttributedString& target, const jam::StyleSheet& style, const jam::Properties& snapshot, int colourId)
        {
            const int64_t durationMs { jam::PropertyConvert::toInt64 (snapshot.getProperty (Id::commandDurationMs)) };
            const int64_t minDurationMs { jam::PropertyConvert::toInt64 (style.getDisplayStyle (Id::promptDuration, jam::PropertyValue { defaultMinDurationMs })) };

            if (durationMs >= minDurationMs)
            {
                if (target.size() > 0)
                    addAttributedText (target, " ", colourId);

                addAttributedText (target, getFormattedDuration (durationMs), colourId);
            }
        });
        map.add (jam::String { gitSegmentName }, [] (const jam::String&, jam::AttributedString& target, const jam::StyleSheet& style, const jam::Properties& snapshot, int)
        {
            addPromptGitSegment (target, style, snapshot);
        });
        return map;
    }());

    return functions;
}

static void addPromptSegment (jam::AttributedString& target,
                              const jam::StyleSheet& style,
                              const jam::Properties& segment,
                              const jam::Properties& snapshot,
                              int fallbackColour)
{
    const auto value { jam::PropertyConvert::toString (segment.getProperty (Id::value)) };
    const int colourId { getPromptColourId (jam::PropertyConvert::toString (segment.getProperty (Id::colour)), fallbackColour) };
    const auto& functions { getPromptSegmentFunctions() };

    if (functions.contains (value))
    {
        functions.get (value, target, style, snapshot, colourId);
    }
    else if (value.isNotEmpty())
    {
        if (target.size() > 0)
            addAttributedText (target, " ", colourId);

        addAttributedText (target, value, colourId);
    }
}

static bool hasFileLinkRun (const jam::AttributedString& cells)
{
    const auto& links { cells.getLinks() };

    for (const auto& [range, ordinal] : cells.getLinkRuns())
    {
        jam::ignoreUnused (range);

        if (ordinal >= 0 and ordinal < links.size() and ShellIntegration::isFileUri (links.at (ordinal).uri))
            return true;
    }

    return false;
}

static void addDecoratedFileRun (jam::AttributedString& newCells,
                                 const jam::AttributedString& oldCells,
                                 const jam::StyleSheet& style,
                                 const jam::GitDocument* gitDocument,
                                 const jam::File& file,
                                 jam::Range<int> fullRange,
                                 jam::Range<int> clippedRange,
                                 bool showIcons,
                                 bool showGit)
{
    const int iconId { jam::StyleSheet::getFileIconId (file) };
    const int iconColourId { jam::StyleSheet::getFileIconColourId (iconId) };

    if (showIcons and clippedRange.getStart() == fullRange.getStart())
    {
        const auto icon { style.getIcon (iconId) };

        if (icon.isNotEmpty())
            addAttributedText (newCells, jam::String { icon } + " ", iconColourId);
    }

    const int newRunStart { newCells.size() };
    newCells.append (oldCells, clippedRange);

    if (showIcons)
    {
        const auto fileColourSlot { newCells.addColourId (iconColourId) };

        for (int atomIndex { newRunStart }; atomIndex < newCells.size(); ++atomIndex)
            if (newCells.at (atomIndex).colourId == jam::AttributedChar::colourIdNone)
                newCells.setForeground (atomIndex, fileColourSlot);
    }

    if (showGit and clippedRange.getEnd() == fullRange.getEnd() and gitDocument != nullptr)
    {
        if (const auto badge { getGitBadgeStyle (gitDocument->getStatus (file)) }; badge.has_value())
        {
            const auto& [gitIconId, gitColourId] { *badge };
            const auto glyph { style.getIcon (gitIconId) };

            if (glyph.isNotEmpty())
                addAttributedText (newCells, jam::String { " " } + glyph, gitColourId);
        }
    }
}

static void addDecoratedListingSlice (jam::AttributedString& newCells,
                                      const jam::AttributedString& oldCells,
                                      const jam::StyleSheet& style,
                                      const jam::GitDocument* gitDocument,
                                      int sliceStart,
                                      int sliceEnd,
                                      bool showIcons,
                                      bool showGit)
{
    const auto& links { oldCells.getLinks() };
    int cursor { sliceStart };

    for (const auto& [range, ordinal] : oldCells.getLinkRuns())
    {
        if (ordinal >= 0 and ordinal < links.size() and range.getEnd() > cursor and range.getStart() < sliceEnd)
        {
            const std::string_view uri { links.at (ordinal).uri };

            if (ShellIntegration::isFileUri (uri))
            {
                const int runStart { jam::findMaximum (range.getStart(), cursor) };
                const int runEnd { jam::findMinimum (range.getEnd(), sliceEnd) };

                if (runStart > cursor)
                    newCells.append (oldCells, { cursor, runStart });

                addDecoratedFileRun (newCells,
                                     oldCells,
                                     style,
                                     gitDocument,
                                     ShellIntegration::getLocalFile (uri),
                                     range,
                                     { runStart, runEnd },
                                     showIcons,
                                     showGit);
                cursor = runEnd;
            }
        }
    }

    if (sliceEnd > cursor)
        newCells.append (oldCells, { cursor, sliceEnd });
}

static void addPromptHeaderLine (const jam::StyleSheet& style,
                                 jam::Document& document,
                                 jam::Document::Element& root,
                                 jam::Document::Element& line,
                                 const jam::Properties& promptConfig,
                                 const jam::Properties& snapshot)
{
    jam::AttributedString leftCells;
    jam::AttributedString rightCells;

    for (int index { 0 }; index < promptConfig.getNumChildren(); ++index)
    {
        const auto segment { promptConfig.getChild (index) };

        if (jam::PropertyConvert::toInt (segment.getProperty (Id::line, jam::PropertyValue { 1 })) == 1)
        {
            const bool isRight { jam::PropertyConvert::toString (segment.getProperty (Id::align)).compareIgnoreCase (Id::right.toStringView()) == 0 };
            addPromptSegment (isRight ? rightCells : leftCells, style, segment, snapshot, map::ColourId::promptFrameColourId);
        }
    }

    if (leftCells.size() == 0)
        addAttributedText (leftCells, defaultFrameTop, map::ColourId::promptFrameColourId);

    jam::AttributedString headerCells;
    int gapColumn { 0 };

    if (rightCells.size() > 0)
    {
        headerCells.append (leftCells, { 0, leftCells.size() });
        gapColumn = headerCells.size();
        headerCells.append (" ", jam::AttributedChar {});
        headerCells.append (rightCells, { 0, rightCells.size() });
    }
    else
    {
        headerCells = std::move (leftCells);
    }

    if (headerCells.size() > 0)
    {
        auto segments (jam::ReflowDocument::getCellSegments (headerCells));
        auto* header { document.addLine (root, line.previousSibling, std::move (headerCells), std::move (segments)) };
        header->add<int64_t> (Id::outputBlock, jam::ReflowDocument::noOutputBlock);
        header->add<int64_t> (Id::gridStart, jam::ReflowDocument::noGridStart);
        header->add<int64_t> (Id::prompt, jam::ReflowDocument::noPrompt);
        header->add<int> (Id::commandStart, 0);
        header->add<bool> (Id::isWrapped, false);
        header->add<bool> (Id::isFilled, false);
        header->add<int64_t> (Id::lineIndex, *line.get<int64_t> (Id::lineIndex));

        if (rightCells.size() > 0)
            header->add<int> (Id::flex, gapColumn);
    }
}

static void setPromptLine (const jam::StyleSheet& style,
                           const EmptyTerminalProcessor& terminalProcessor,
                           jam::Document& document,
                           jam::Document::Element& root,
                           jam::Document::Element& line,
                           int64_t promptId,
                           const jam::Properties& snapshot)
{
    const auto promptConfig { style.getConfig (jam::Identifier::toType (Id::prompt)) };
    const bool isCollapsed { isTransientCollapsed (style, terminalProcessor, promptId) };
    const int exitStatus { jam::PropertyConvert::toInt (snapshot.getProperty (Id::exitStatus)) };

    if (not isCollapsed)
        addPromptHeaderLine (style, document, root, line, promptConfig, snapshot);

    auto* oldCells { line.get<jam::AttributedString> (Id::cells) };

    if (oldCells != nullptr)
    {
        const auto prefixCells { getPrefixText (style, promptConfig, isCollapsed, exitStatus) };
        const int storedCommandStart { jam::findMaximum (0, line.get<int> (Id::commandStart, 0)) };
        const int sliceStart { jam::findMinimum (oldCells->size(), storedCommandStart) };
        jam::AttributedString newCells;
        newCells.append (prefixCells, { 0, prefixCells.size() });

        if (sliceStart < oldCells->size())
            newCells.append (*oldCells, { sliceStart, oldCells->size() });

        *oldCells = std::move (newCells);
        auto* tokens { line.get<jam::Document::Tokens> (Id::tokens) };
        EXPECT (tokens != nullptr);
        *tokens = jam::ReflowDocument::getCellSegments (*oldCells);
        line.add<int> (Id::offset, prefixCells.size() - storedCommandStart);
        auto* commandStart { line.get<int> (Id::commandStart) };
        EXPECT (commandStart != nullptr);
        *commandStart = prefixCells.size();
        line.add<int> (Id::prefix, prefixCells.size());
    }
}

static void addDecoratedGridLine (jam::AttributedString& newCells,
                                    const jam::AttributedString& oldCells,
                                    jam::Document::Element& line,
                                    const jam::StyleSheet& style,
                                    const jam::GitDocument* gitDocument,
                                    bool showIcons,
                                    bool showGit)
{
    if (auto* entries { line.get<jam::Document::Tokens> (Id::tokens) }; entries != nullptr)
    {
        for (size_t index { 0 }; index < entries->size(); ++index)
        {
            auto& entry { entries->at (index) };
            const int oldStart { static_cast<int> (entry.offset()) };
            const int oldEnd { static_cast<int> (entry.span.getEnd()) };
            const int gutterEnd { index + 1 < entries->size() ? static_cast<int> (entries->at (index + 1).offset()) : oldCells.size() };
            const int newStart { newCells.size() };
            addDecoratedListingSlice (newCells, oldCells, style, gitDocument, oldStart, oldEnd, showIcons, showGit);
            const int newEnd { newCells.size() };
            entry.setSpan (static_cast<size_t> (newStart), static_cast<size_t> (newEnd));

            for (int gutterIndex { oldEnd }; gutterIndex < gutterEnd; ++gutterIndex)
                newCells.set (newCells.size(), oldCells.at (gutterIndex));
        }
    }
}

static void setListingLine (const jam::StyleSheet& style,
                            jam::Document::Element& line,
                            const jam::GitDocument* gitDocument,
                            bool showIcons,
                            bool showGit)
{
    auto* oldCells { line.get<jam::AttributedString> (Id::cells) };

    if (oldCells != nullptr)
    {
        jam::AttributedString newCells;

        if (jam::ReflowDocument::isGridLine (line))
        {
            addDecoratedGridLine (newCells, *oldCells, line, style, gitDocument, showIcons, showGit);
            *oldCells = std::move (newCells);
        }
        else
        {
            addDecoratedListingSlice (newCells, *oldCells, style, gitDocument, 0, oldCells->size(), showIcons, showGit);
            *oldCells = std::move (newCells);
            auto* tokens { line.get<jam::Document::Tokens> (Id::tokens) };
            EXPECT (tokens != nullptr);
            *tokens = jam::ReflowDocument::getCellSegments (*oldCells);
        }
    }
}

static void setDocumentLine (const jam::StyleSheet& target,
                             const EmptyTerminalProcessor& terminalProcessor,
                             jam::Document& document,
                             jam::Document::Element& root,
                             jam::Document::Element& line,
                             const jam::GitDocument* gitDocument,
                             bool promptEnabled,
                             bool showIcons,
                             bool showGit)
{
    const int64_t promptId { line.get<int64_t> (Id::prompt, jam::ReflowDocument::noPrompt) };

    if (promptEnabled and promptId != jam::ReflowDocument::noPrompt)
    {
        if (promptId < 0)
        {
            document.removeChild (root, line);
        }
        else
        {
            if (const auto snapshot { getPromptSnapshot (terminalProcessor, promptId) }; snapshot.isValid())
                setPromptLine (target, terminalProcessor, document, root, line, promptId, snapshot);
        }
    }
    else if ((showIcons or showGit)
             and line.get<int64_t> (Id::outputBlock, jam::ReflowDocument::noOutputBlock) != jam::ReflowDocument::noOutputBlock)
    {
        if (const auto* cells { line.get<jam::AttributedString> (Id::cells) }; cells != nullptr and hasFileLinkRun (*cells))
            setListingLine (target, line, gitDocument, showIcons, showGit);
    }
}

static void setDocument (const jam::StyleSheet& target, const EmptyTerminalProcessor& terminalProcessor, jam::Document& document)
{
    auto* root { document.getRoot() };

    if (root != nullptr)
    {
        const bool promptEnabled { jam::PropertyConvert::toBool (target.getDisplayStyle (Id::prompt, jam::PropertyValue { true })) };
        const bool showIcons { jam::PropertyConvert::toBool (target.getDisplayStyle (Id::lsIcons, jam::PropertyValue { true })) };
        const bool showGit { jam::PropertyConvert::toBool (target.getDisplayStyle (Id::lsGit, jam::PropertyValue { true })) };
        const auto gitDocument { showGit ? terminalProcessor.getGitDocument() : nullptr };

        for (auto* line { root->firstChild }; line != nullptr;)
        {
            auto* next { line->nextSibling };
            setDocumentLine (target, terminalProcessor, document, *root, *line, gitDocument.get(), promptEnabled, showIcons, showGit);
            line = next;
        }
    }
}

void EmptyStyle::registerStyle (jam::StyleSheet& style, const EmptyTerminalProcessor& terminalProcessor)
{
    style.registerDocument ([&terminalProcessor] (const jam::StyleSheet& target, jam::Document& document)
    {
        setDocument (target, terminalProcessor, document);
    });
}
