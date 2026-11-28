#include "Theme.h"

#include <QHash>
#include <QRegularExpression>

namespace Theme {
namespace {
// Shared values for Qt stylesheets, widget geometry and custom painting.
const QHash<QString, QString> &tokens() {
    static const QHash<QString, QString> values{
        {"workspaceSurface", "#1C1C1C"},
        {"mediaSurface", "#1E1E1E"},
        {"panelSurface", "#202020"},
        {"sectionSurface", "#222222"},
        {"navigationSurface", "#242424"},
        {"cardSurface", "#262626"},
        {"editorSurface", "#292929"},
        {"fieldSurface", "#2B2B2B"},
        {"raisedSurface", "#303030"},
        {"controlHover", "#333333"},
        {"fieldHover", "#353535"},
        {"navigationSelected", "#3D3D3D"},
        {"hoverStrong", "#414141"},
        {"separatorStrong", "#505050"},
        {"fieldBorder", "#5E5E5E"},
        {"selectionFill", "#626262"},
        {"focusBorder", "#B8B8B8"},
        {"textMuted", "#B8B8B8"},
        {"primaryActionPressed", "#B8B8B8"},
        {"controlSelected", "#B8B8B8"},
        {"divider", "#414141"},
        {"commentFocusBorder", "#929292"},
        {"formLabelText", "#D2D2D2"},
        {"text", "#F4F4F4"},
        {"textSoft", "#E5E5E5"},
        {"textBright", "#FFFFFF"},
        {"primaryAction", "#D2D2D2"},
        {"primaryActionHover", "#E6E6E6"},
        {"commentAction", "#CBCBCB"},
        {"textSecondary", "#E0E0E0"},
        {"textDisabledSoft", "#929292"},
        {"textDisabled", "#999999"},
        {"textDisabledDim", "#888888"},
        {"selectionMarker", "#AAAAAA"},
        {"calendarTextMuted", "#ABABAB"},
        {"textMutedDim", "#A0A0A0"},
        {"learningMutedDark", "#A7A7A7"},
        {"mediaTextMuted", "#A8A8A8"},
        {"commentTextMuted", "#B3B3B3"},
        {"iconMuted", "#B5B5B5"},
        {"iconSecondary", "#CCCCCC"},
        {"paletteMidText", "#969696"},
        {"commentText", "#F1F1F1"},
        {"mediaTitleText", "#F5F5F5"},
        {"gridBorder", "#373737"},
        {"panelBorder", "#383838"},
        {"mediaCardBorder", "#3A3A3A"},
        {"mediaEpisodeBorder", "#3E3E3E"},
        {"segmentBorder", "#404040"},
        {"learningCardBorder", "#424242"},
        {"mediaControlBorder", "#454545"},
        {"editorBorder", "#484848"},
        {"scrollbarHover", "#5A5A5A"},
        {"segmentFocus", "#666666"},
        {"separatorEmphasized", "#737373"},
        {"calendarControlFocus", "#777777"},
        {"tableSelectionText", "#EAEAEA"},
        {"accent", "#7FA7E2"},
        {"documentDirty", "#91ADC2"},
        {"success", "#66BB6A"},
        {"error", "#DC503C"},
        {"destructiveIcon", "#FF9F99"},
        {"warning", "#FBC02D"},
        {"partialSuccess", "#9CCC65"},
        {"info", "#64B5F6"},
        {"pursuitIndicator", "#81C784"},
        {"attachmentIndicator", "#BDBDBD"},
        {"statusIdle", "#9E9E9E"},
        {"taskPriority", "#DEA760"},
        {"statusInProgress", "#84B7EC"},
        {"statusCompleted", "#83C795"},
        {"statusCancelled", "#E68484"},
        {"mediaInProgress", "#9DBFF2"},
        {"mediaCompleted", "#9DCCAE"},
        {"mediaWarning", "#E1BC84"},
        {"mediaCancelled", "#E0A29D"},
        {"watchedSurface", "#293831"},
        {"watchedText", "#B8D9C1"},
        {"watchedBorder", "#3F5949"},
        {"mediaProgress", "#536D8D"},
        {"ideaInitial", "#AAB8CC"},
        {"ideaExploration", "#C3AED8"},
        {"ideaDevelopment", "#D8BE91"},
        {"ideaCompleted", "#A8C5B0"},
        {"calendarControlSelected", "#344553"},
        {"calendarControlSelectedBorder", "#526B7D"},
        {"calendarRoutineSurface", "#344934"},
        {"calendarTaskSurface", "#354C60"},
        {"calendarEntrySurface", "#30485B"},
        {"calendarReminder", "#D39A55"},
        {"calendarRoutineAccent", "#819D78"},
        {"calendarEntryAccent", "#7799B3"},
        {"calendarEntryFocus", "#C8D8E2"},
        {"calendarEntryText", "#F1F4F6"},
        {"calendarEntryTextSecondary", "#CAD5DC"},
        {"calendarCurrentTime", "#D27B5E"},
        {"calendarTodayHeader", "#2B3740"},
        {"calendarTodayText", "#DBE6EE"},
        {"calendarTodayWeek", "#20272D"},
        {"calendarMinorGrid", "#2A2A2A"},
        {"calendarTodayMonth", "#252E35"},
        {"domainSectionAccent", "#708FA6"},
        {"domainListSelection", "#394650"},

        {"calendarEntryDivider", "rgba(128, 128, 128, 55)"},
        {"calendarLinkHover", "rgba(255, 255, 255, 38)"},
        {"contextCardBorder", "rgba(128, 128, 128, 70)"},
        {"contextActionHover", "rgba(128, 128, 128, 45)"},
        {"domainTreeHover", "rgba(255, 255, 255, 0.05)"},
        {"domainTreeSelection", "rgba(100, 181, 246, 0.18)"},
        {"splitterFill", "rgba(255, 255, 255, 0.25)"},
        {"ideaCardBorder", "rgba(255, 255, 255, 34)"},
        {"ideaCardHover", "rgba(255, 255, 255, 18)"},
        {"chromeDivider", "rgba(255, 255, 255, 0.20)"},
        {"toastSurface", "rgba(32, 32, 32, 0.94)"},
        {"toastBorder", "rgba(255, 255, 255, 0.18)"},
        {"learningStateSurface", "rgba(127, 127, 127, 32)"},
        {"progressTrack", "rgba(127, 127, 127, 50)"},
        {"progressFill", "rgba(127, 127, 127, 160)"},
        {"mediaOverlay", "rgba(25, 25, 25, 110)"},
        {"navigationDivider", "rgba(255, 255, 255, 0.07)"},
        {"contextCardNeutral", "rgba(128, 128, 128, 18)"},
        {"learningMutedLight", "#626262"},
        {"navigationRowHover", "#1AFFFFFF"},
        {"listRowHover", "#12FFFFFF"},
        {"rssItemHover", "#0EFFFFFF"},
        {"rssItemExpanded", "#08FFFFFF"},
        {"mediaScrim", "#96000000"},

        {"fontOverline", "10"},
        {"fontCaption", "11"},
        {"fontSmall", "12"},
        {"fontCompact", "13"},
        {"fontBody", "14"},
        {"fontRowTitle", "15"},
        {"fontControlTitle", "16"},
        {"fontCardTitle", "17"},
        {"fontSectionTitle", "18"},
        {"fontSectionHeading", "19"},
        {"fontHeading", "20"},
        {"fontCountdown", "22"},
        {"fontStudyAnswer", "26"},
        {"fontDisplay", "34"},
        {"fontStudyCount", "54"},
        {"uiFontFamily", "Bahnschrift"},
        {"navigationFontFamily", "Segoe UI"},

        {"spaceHairline", "1"},
        {"spaceXXSmall", "2"},
        {"spaceIndicator", "3"},
        {"spaceXSmall", "4"},
        {"spaceTight", "5"},
        {"spaceDense", "7"},
        {"spaceCompact", "6"},
        {"spaceSmall", "8"},
        {"spaceToastVertical", "9"},
        {"spaceControl", "10"},
        {"spaceMedium", "12"},
        {"spaceForm", "14"},
        {"spaceButtonHorizontal", "15"},
        {"spaceLarge", "16"},
        {"spaceSection", "20"},
        {"spacePage", "24"},
        {"radiusSubtle", "2"},
        {"radiusTiny", "3"},
        {"radiusControl", "4"},
        {"radiusInput", "5"},
        {"radiusButton", "6"},
        {"radiusToast", "7"},
        {"radiusCard", "8"},

        {"navigationListWidth", "300"},
        {"actionMenuWidth", "300"},
        {"menuRowHeight", "36"},
        {"comboArrowWidth", "32"},
        {"comboMaxWidth", "320"},
        {"selectionMarkerWidth", "3"},
        {"navigationCardHeight", "54"},
        {"tabHeight", "37"},
        {"sidebarIconWidth", "26"},
        {"tabIconSourceSize", "32"},
        {"dateTimeFieldHeight", "36"},
        {"sidebarRowHeight", "31"},
        {"scrollbarWidth", "10"},
        {"scrollbarHandleMinHeight", "28"},
        {"mediaProgressHeight", "15"},
        {"searchFieldHeight", "42"},
        {"learningCardWidth", "760"},
        {"learningProgressHeight", "4"},
        {"learningProgressMinWidth", "48"},
        {"learningProgressMaxWidth", "144"},
        {"dialogMinWidth", "460"},
        {"formFieldHeight", "38"},
        {"formActionHeight", "36"},
        {"formActionWidth", "60"},
        {"formPrimaryWidth", "80"},
        {"iconTiny", "13"},
        {"iconSmall", "14"},
        {"iconStandard", "16"},
        {"iconAction", "18"},
        {"iconNavigation", "22"},
        {"borderWidth", "1"},
        {"accentBorderWidth", "2"},
        {"fontWeightNormal", "400"},
        {"fontWeightMedium", "500"},
        {"fontWeightEmphasis", "600"},
    };
    return values;
}
}

QString value(const char *name) {
    return tokens().value(QString::fromLatin1(name));
}

QColor color(const char *name) {
    return QColor::fromString(value(name));
}

int metric(const char *name) {
    return value(name).toInt();
}

QSize iconSize(const char *name) {
    const int size = metric(name);
    return {size, size};
}

QString style(const char *sheet) {
    static const QRegularExpression token(R"(\$\{([A-Za-z]+)\})");
    const QString source = QString::fromLatin1(sheet);
    QString result;
    qsizetype offset = 0;
    for (const auto &match : token.globalMatch(source)) {
        result += QStringView(source).sliced(offset, match.capturedStart() - offset);
        result += tokens().value(match.captured(1));
        offset = match.capturedEnd();
    }
    result += QStringView(source).sliced(offset);
    return result;
}

const char calendarCurrentTimeLabel[] = R"(
    background: ${calendarCurrentTime}; color: ${workspaceSurface}; padding: ${spaceHairline}px ${spaceXSmall}px; font-size: ${fontCaption}px; font-weight: ${fontWeightEmphasis};
)";

const char calendarCurrentTimeLine[] = "background: ${calendarCurrentTime};";

const char calendarDateLabel[] = "color: ${textSoft}; font-size: ${fontRowTitle}px; font-weight: ${fontWeightEmphasis};";

const char calendarEntryLink[] = R"(
    QToolButton { background: transparent; border: ${borderWidth}px solid transparent; padding: 0; }
    QToolButton:hover { background: ${calendarLinkHover}; }
    QToolButton:focus { border-color: ${calendarEntryFocus}; }
)";

const char calendarEntrySeparator[] = "background: ${calendarEntryDivider};";

const char calendarEntryTitle[] = "font-size: ${fontSmall}px;";

const char calendarMonthDay[] = R"(
    QToolButton { color: %1; background: transparent; border: ${borderWidth}px solid transparent; }
    QToolButton:hover { background: ${controlHover}; }
    QToolButton:focus { border-color: ${calendarControlFocus}; }
)";

const char calendarMonthHeading[] = "background: ${sectionSurface}; color: ${calendarTextMuted};";

const char calendarPastHeading[] = "font-size: ${fontBody}px; color: ${iconMuted};";

const char calendarTodayHeading[] = "background: ${calendarTodayHeader}; color: ${calendarTodayText}; border-left: ${borderWidth}px solid ${gridBorder};";

const char calendarToolButton[] = R"(
    QToolButton {
        background: ${navigationSurface};
        color: ${textSoft};
        border: ${borderWidth}px solid ${divider};
        border-radius: 0;
        padding: 0 ${spaceCompact}px;
    }
    QToolButton:hover, QToolButton:pressed { background: ${controlHover}; }
    QToolButton:checked { background: ${calendarControlSelected}; border-color: ${calendarControlSelectedBorder}; }
    QToolButton:focus { border-color: ${calendarControlFocus}; }
)";

const char calendarUpcomingHeading[] = "font-size: ${fontControlTitle}px;";

const char calendarWeekSurface[] = "background: ${sectionSurface};";

const char calendarWeekdayHeading[] = "background: ${sectionSurface}; color: ${calendarTextMuted}; border-left: ${borderWidth}px solid ${gridBorder};";

const char chromeSeparator[] = "background: ${chromeDivider}; border: none;";

const char comboPopup[] = "QAbstractItemView { background: ${navigationSurface}; border: ${borderWidth}px solid ${fieldBorder}; border-radius: 0; }";

const char comments[] = R"(
    QDialog#commentsDialog, QWidget#commentFeed {
        background: ${panelSurface};
    }
    QWidget#commentRow {
        background: ${fieldSurface};
        border-radius: ${radiusToast}px;
    }
    QLabel#commentBody {
        color: ${commentText};
        font-size: ${fontBody}px;
    }
    QLabel#commentTime, QLabel#commentDate, QLabel#commentEmpty {
        color: ${commentTextMuted};
    }
    QLabel#commentTime {
        font-size: ${fontCaption}px;
    }
    QLabel#commentDate {
        font-size: ${fontSmall}px;
    }
    QFrame#commentDivider {
        background: ${navigationSelected};
    }
    QToolButton#commentMenu {
        color: transparent;
        background: transparent;
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusControl}px;
        font-size: ${fontCardTitle}px;
        font-weight: ${fontWeightEmphasis};
    }
    QToolButton#commentMenu[hovered="true"], QToolButton#commentMenu:focus {
        color: ${textSecondary};
    }
    QToolButton#commentMenu:hover {
        background: ${navigationSelected};
    }
    QToolButton#commentMenu:focus {
        border-color: ${commentFocusBorder};
    }
    QToolButton#commentMenu::menu-indicator {
        image: none;
    }
    QPlainTextEdit#commentInput {
        background: ${editorSurface};
        color: ${commentText};
        selection-background-color: ${selectionFill};
        selection-color: ${textBright};
        border: ${borderWidth}px solid ${editorBorder};
        border-radius: ${radiusButton}px;
        font-size: ${fontBody}px;
    }
    QPlainTextEdit#commentInput:focus {
        border-color: ${commentFocusBorder};
    }
    QPushButton#commentSubmit {
        background: ${commentAction};
        color: ${panelSurface};
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusInput}px;
        padding: ${spaceDense}px ${spaceMedium}px;
        font-weight: ${fontWeightEmphasis};
    }
    QPushButton#commentSubmit:hover {
        background: ${textSecondary};
    }
    QPushButton#commentSubmit:focus {
        border-color: ${textBright};
    }
    QPushButton#commentSubmit:disabled {
        background: ${controlHover};
        color: ${textDisabled};
    }
)";

const char contextCard[] = R"(
    QFrame#contextCard {
        background-color: %1;
        border: ${borderWidth}px solid ${contextCardBorder};
        border-radius: ${radiusCard}px;
    }
    QToolButton {
        background: transparent;
        border: 0;
        border-radius: ${radiusControl}px;
    }
    QToolButton:hover, QToolButton:focus {
        background: ${contextActionHover};
    }
    QToolButton::menu-indicator { image: none; }
)";

const char datePicker[] = R"(
    QCalendarWidget QWidget#qt_calendar_navigationbar {
        background: ${raisedSurface};
    }
    QCalendarWidget QToolButton {
        color: ${text};
        background: transparent;
    }
    QCalendarWidget QToolButton:hover {
        background: ${hoverStrong};
    }
    QCalendarWidget QAbstractItemView {
        background: ${navigationSurface};
        selection-background-color: ${separatorStrong};
        selection-color: ${text};
    }
)";

const char dateTimeButton[] = R"(
    QPushButton#dateTimeField {
        min-height: ${dateTimeFieldHeight}px;
        padding: 0 ${spaceMedium}px;
        text-align: left;
        font-family: "${uiFontFamily}";
        font-size: ${fontBody}px;
        font-weight: ${fontWeightMedium};
        color: ${text};
        background: ${fieldSurface};
        border: ${borderWidth}px solid ${fieldBorder};
        border-radius: 0;
    }
    QPushButton#dateTimeField:hover {
        background: ${fieldHover};
    }
    QPushButton#dateTimeField:pressed {
        background: ${hoverStrong};
    }
    QPushButton#dateTimeField:focus {
        border-color: ${focusBorder};
    }
)";

const char dateTimePreview[] = "color: ${text}; background: ${raisedSurface}; padding: ${spaceSmall}px ${spaceMedium}px;";

const char documentCompleteness[] = "color: ${textMutedDim}; font-size: ${fontCaption}px;";

const char documentPanel[] = R"(
    QWidget#documentEditorPanel {
        background: palette(base);
    }
    QWidget#documentEditor {
        background: palette(base);
        border: none;
    }
)";

const char domainSidebar[] = R"(
    QWidget#sidebarPanel, QWidget#sidebarContent,
    QWidget#taskPanel, QWidget#pursuitPanel, QWidget#flashcardsPanel,
    QWidget#attachmentsPanel,
    QScrollArea#sidebarScrollArea {
        background: ${workspaceSurface};
        border: none;
    }
    QWidget#sidebarList {
        background: ${workspaceSurface};
        border-left: ${borderWidth}px solid ${panelBorder};
    }
    QPushButton#taskSectionButton,
    QPushButton#pursuitSectionButton,
    QPushButton#flashcardSectionButton,
    QPushButton#attachmentSectionButton {
        min-height: ${sidebarRowHeight}px;
        padding: 0 ${spaceControl}px;
        color: ${textSoft};
        background: ${cardSurface};
        border: none;
        border-bottom: ${borderWidth}px solid ${panelBorder};
        border-radius: 0;
        text-align: left;
        font-size: ${fontSmall}px;
        font-weight: ${fontWeightEmphasis};
    }
    QWidget#flashcardSectionHeader {
        min-height: ${sidebarRowHeight}px;
        background: ${cardSurface};
        border-bottom: ${borderWidth}px solid ${panelBorder};
    }
    QPushButton#flashcardSectionButton {
        background: transparent;
        border-bottom: none;
    }
    QLabel#flashcardSectionStatus {
        background: transparent;
        padding-right: ${spaceControl}px;
        font-size: ${fontOverline}px;
    }
    QPushButton#taskSectionButton:hover,
    QPushButton#pursuitSectionButton:hover,
    QPushButton#attachmentSectionButton:hover,
    QPushButton#flashcardSectionButton:hover {
        background: ${raisedSurface};
    }
    QPushButton#taskSectionButton:focus,
    QPushButton#pursuitSectionButton:focus,
    QPushButton#attachmentSectionButton:focus,
    QPushButton#flashcardSectionButton:focus {
        border-left: ${accentBorderWidth}px solid ${domainSectionAccent};
    }
    QTreeView#pursuitTree {
        background: ${workspaceSurface};
        border: none;
        outline: none;
    }
    QTreeView#pursuitTree::item {
        border: none;
        padding: ${spaceXXSmall}px ${spaceIndicator}px;
    }
    QListView#taskList, QListView#flashcardList, QListView#attachmentList {
        background: ${workspaceSurface};
        border: none;
        outline: none;
    }
    QListView#taskList::item, QListView#flashcardList::item,
    QListView#attachmentList::item {
        border: none;
        padding: ${spaceXXSmall}px ${spaceIndicator}px;
    }
    QTreeView#pursuitTree::item:hover,
    QListView#taskList::item:hover, QListView#flashcardList::item:hover,
    QListView#attachmentList::item:hover {
        background: ${raisedSurface};
    }
    QTreeView#pursuitTree::item:selected,
    QListView#taskList::item:selected, QListView#flashcardList::item:selected,
    QListView#attachmentList::item:selected {
        background: ${domainListSelection};
        color: ${textSoft};
    }
    QScrollBar:vertical {
        width: ${scrollbarWidth}px;
        background: ${workspaceSurface};
        margin: 0;
    }
    QScrollBar::handle:vertical {
        min-height: ${scrollbarHandleMinHeight}px;
        margin: ${spaceXXSmall}px;
        background: ${editorBorder};
        border-radius: ${radiusTiny}px;
    }
    QScrollBar::handle:vertical:hover {
        background: ${scrollbarHover};
    }
    QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
    QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
        height: 0;
        background: transparent;
    }
)";

const char domainSidebarViewport[] = "QWidget#qt_scrollarea_viewport { background: ${workspaceSurface}; }";

const char domainView[] = R"(
    QWidget#domainView {
        background: palette(base);
    }
    QWidget#domainView[navigationMode="true"] {
        background: transparent;
    }
    QTreeView#domainTree, QTreeView#pursuitTree {
        background: palette(base);
        border: none;
        outline: none;
    }
    QTreeView::item {
        padding: ${spaceXXSmall}px ${spaceXSmall}px;
    }
    QTreeView::item:hover {
        background: ${domainTreeHover};
    }
    QTreeView::item:selected {
        background: ${domainTreeSelection};
    }
    QTreeView#domainTree[navigationMode="true"] {
        background: transparent;
    }
    QTreeView#domainTree[navigationMode="true"]::item:hover {
        background: ${raisedSurface};
    }
    QTreeView#domainTree[navigationMode="true"]::item:selected {
        background: ${navigationSelected};
    }
    QWidget#documentMetadataBar {
        background: ${sectionSurface};
        border-top: ${borderWidth}px solid ${panelBorder};
    }
)";

const char flatList[] = "QListWidget { background: transparent; border: 0; outline: 0; }";

const char flatToolButton[] = "QToolButton { border: none; padding: 0; margin: 0; }";

const char formDialog[] = R"(
    QLabel[formLabel="true"] {
        color: ${formLabelText};
        font-family: "${uiFontFamily}";
        font-size: ${fontCompact}px;
        font-weight: ${fontWeightMedium};
    }
    QLineEdit[formField="true"], QPlainTextEdit[formField="true"], QTextEdit[formField="true"] {
        background: ${fieldSurface};
        color: ${text};
        border: ${borderWidth}px solid ${fieldBorder};
        border-radius: 0;
        padding: ${spaceSmall}px ${spaceMedium}px;
        font-family: "${uiFontFamily}";
        font-size: ${fontBody}px;
        selection-background-color: ${selectionFill};
        selection-color: ${textBright};
    }
    QLineEdit[formField="true"] { padding: 0 ${spaceMedium}px; }
    QLineEdit[formField="true"]:focus, QPlainTextEdit[formField="true"]:focus,
    QTextEdit[formField="true"]:focus { border-color: ${focusBorder}; }
    QFrame#formDialogFooter { border-top: ${borderWidth}px solid ${divider}; }
    QDialogButtonBox#formDialogActions { button-layout: 3; }
    QPushButton[formAction="true"] {
        min-height: ${formActionHeight}px;
        min-width: ${formActionWidth}px;
        padding: 0 ${spaceButtonHorizontal}px;
        font-family: "${uiFontFamily}";
        font-size: ${fontBody}px;
        font-weight: ${fontWeightMedium};
        color: ${text};
        background: transparent;
        border: ${borderWidth}px solid ${fieldBorder};
        border-radius: 0;
    }
    QPushButton[formAction="true"]:hover { background: ${fieldHover}; }
    QPushButton[formAction="true"]:pressed { background: ${hoverStrong}; }
    QPushButton[formPrimary="true"] {
        min-width: ${formPrimaryWidth}px;
        color: ${panelSurface};
        background: ${primaryAction};
        border-color: ${primaryAction};
    }
    QPushButton[formPrimary="true"]:hover { background: ${primaryActionHover}; }
    QPushButton[formPrimary="true"]:pressed { background: ${primaryActionPressed}; }
    QPushButton[formAction="true"]:focus { border-color: ${textBright}; }
    QPushButton[formAction="true"]:disabled {
        color: ${textDisabledSoft};
        background: transparent;
        border-color: ${divider};
    }
)";

const char ideaPhases[] = R"(
    QLabel#ideaPhaseName[phaseId="1"] { color: ${ideaInitial}; }
    QLabel#ideaPhaseName[phaseId="2"] { color: ${ideaExploration}; }
    QLabel#ideaPhaseName[phaseId="3"] { color: ${ideaDevelopment}; }
    QLabel#ideaPhaseName[phaseId="5"] { color: ${ideaCompleted}; }
    QFrame#ideaSeparator {
        background: ${ideaCardBorder};
    }
    QAbstractButton#ideaCard:hover {
        background: ${ideaCardHover};
    }
    QLabel#ideaDescription, QLabel#ideaDate, QLabel#ideaCommentCount, QLabel#ideaContext,
    QLabel#ideaPhaseEmpty {
        color: ${textMuted};
    }
    QToolButton#ideaActions {
        background: transparent;
        border: none;
        border-radius: ${radiusControl}px;
    }
    QToolButton#ideaActions:hover, QToolButton#ideaActions:focus {
        background: ${hoverStrong};
    }
    QToolButton#ideaActions::menu-indicator {
        image: none;
    }
)";

const char learningAnswer[] = "font-size: ${fontStudyAnswer}px;";

const char learningCountdown[] = "font-size: ${fontCountdown}px;";

const char learningHint[] = "font-size: ${fontSectionTitle}px; color: %1;";

const char learningProgress[] = R"(
    QProgressBar {
        background: ${progressTrack};
        border: none;
        border-radius: ${radiusSubtle}px;
    }
    QProgressBar::chunk {
        background: ${progressFill};
        border-radius: ${radiusSubtle}px;
    }
)";

const char learningQuestion[] = "font-size: ${fontDisplay}px; font-weight: ${fontWeightEmphasis};";

const char learningSession[] = R"(
    QLabel#learningDueCount { font-size: ${fontStudyCount}px; font-weight: ${fontWeightEmphasis}; }
    QLabel#learningDueBreakdown { font-size: ${fontRowTitle}px; color: %1; }
    QLabel#learningMutedText { color: %1; }
    QPushButton#learningStart { font-size: ${fontControlTitle}px; }
    QLabel#learningState {
        color: %1;
        background: ${learningStateSurface};
        padding: ${spaceIndicator}px ${spaceCompact}px;
    }
    QLabel#learningQuestion { font-size: ${fontDisplay}px; font-weight: ${fontWeightEmphasis}; }
    QLabel#learningHint { font-size: ${fontSectionTitle}px; color: %1; }
    QLabel#learningAnswer { font-size: ${fontStudyAnswer}px; }
    QScrollArea#learningCardScroll { background: transparent; }
    QToolButton#learningInfo::menu-indicator { image: none; width: 0; }
)";

const char learningSetTitle[] = "font-size: ${fontHeading}px; font-weight: ${fontWeightEmphasis};";

const char learningSets[] = R"(
    QListWidget#shortTermSetsGrid { background: palette(window); }
    QFrame#shortTermSetCard {
        background: transparent;
        border: ${borderWidth}px solid ${learningCardBorder};
        border-radius: 0;
    }
    QProgressBar#shortTermSetProgress {
        background: ${fieldHover};
        border: none;
        border-radius: 0;
    }
    QProgressBar#shortTermSetProgress::chunk {
        background: ${separatorEmphasized};
        border-radius: 0;
    }
)";

const char learningTable[] = R"(
    QTableWidget {
        outline: 0;
        selection-background-color: ${gridBorder};
        selection-color: ${tableSelectionText};
    }
    QTableWidget::item:selected {
        background: ${gridBorder};
        color: ${tableSelectionText};
        border: none;
        border-radius: 0;
    }
)";

const char mainNavigation[] = R"(
    NavigationSidebar {
        background: ${navigationSurface};
        border: none;
        border-right: ${borderWidth}px solid ${fieldBorder};
    }
    QScrollArea#navigationScrollArea,
    QWidget#navigationCardContainer {
        background: ${navigationSurface};
    }
    QFrame#navigationSectionDivider {
        background: ${hoverStrong};
        border: none;
    }
    QWidget#navigationCardHeader {
        background: transparent;
        border: none;
        border-left: ${accentBorderWidth}px solid transparent;
    }
    QWidget#navigationCardHeader:hover {
        background: ${raisedSurface};
    }
    QWidget#navigationCardHeader[active="true"] {
        background: ${navigationSelected};
        border-left-color: ${selectionMarker};
    }
    QWidget#navigationCardText,
    QLabel#navigationCardIcon,
    QLabel#navigationCardTitle,
    QLabel#navigationCardSubtext,
    QToolButton#navigationCardExpand {
        background: transparent;
        border: none;
    }
    QLabel#navigationCardTitle {
        color: ${text};
        font-family: "${uiFontFamily}";
        font-size: ${fontCardTitle}px;
        font-weight: ${fontWeightMedium};
    }
    QLabel#navigationCardSubtext {
        color: ${textMuted};
        font-size: ${fontCaption}px;
    }
    QToolButton#navigationCardExpand {
        padding: 0;
    }
    QToolButton#navigationCardExpand:hover {
        background: ${navigationDivider};
        border-radius: ${radiusSubtle}px;
    }
)";

const char mediaDetail[] = R"(
    QWidget#mediaDetailContent { background: ${mediaSurface}; }
    QLabel#mediaDetailTitle { color: ${mediaTitleText}; font-size: ${fontDisplay}px; font-weight: ${fontWeightEmphasis}; }
    QLabel#mediaSectionTitle { color: ${textSoft}; font-size: ${fontSectionTitle}px; font-weight: ${fontWeightEmphasis}; }
    QLabel#mediaSeasonTitle { color: ${textSoft}; font-size: ${fontRowTitle}px; font-weight: ${fontWeightEmphasis}; }
    QLabel#mediaEpisodeTitle { color: ${textSoft}; font-weight: ${fontWeightEmphasis}; }
    QLabel#mediaMutedText { color: ${textMuted}; }
    QLabel#mediaTmdbRating { color: ${mediaWarning}; font-weight: ${fontWeightEmphasis}; }
    QLabel#mediaWatchedAt { color: ${mediaCompleted}; }
    QLabel#mediaKeyword {
        background: ${raisedSurface};
        color: ${textSoft};
        border-radius: ${radiusControl}px;
        padding: ${spaceIndicator}px ${spaceSmall}px;
    }
    QFrame#mediaSeason, QFrame#mediaEpisode { background: transparent; border: none; }
    QFrame#mediaSeason[separated="true"] { border-top: ${borderWidth}px solid ${separatorEmphasized}; }
    QFrame#mediaEpisode[separated="true"] { border-top: ${borderWidth}px solid ${mediaEpisodeBorder}; }
    QWidget#mediaDetailContent QPushButton,
    QToolButton#mediaTechnicalToggle {
        background: ${cardSurface};
        color: ${textSoft};
        border: ${borderWidth}px solid ${mediaControlBorder};
        border-radius: ${radiusControl}px;
        padding: ${spaceTight}px ${spaceSmall}px;
    }
    QWidget#mediaDetailContent QPushButton:hover,
    QToolButton#mediaTechnicalToggle:hover { background: ${panelBorder}; }
    QWidget#mediaDetailContent QPushButton:disabled { color: ${textDisabledDim}; }
    QWidget#mediaDetailContent QPushButton#mediaEpisodeWatchedButton:checked {
        background: ${watchedSurface};
        color: ${watchedText};
        border-color: ${watchedBorder};
    }
    QToolButton#mediaDetailBack, QToolButton#mediaSeasonToggle {
        background: transparent;
        border: none;
        padding: ${spaceCompact}px;
    }
    QToolButton#mediaDetailBack:hover, QToolButton#mediaDetailBack:focus,
    QToolButton#mediaSeasonToggle:hover, QToolButton#mediaSeasonToggle:focus {
        background: ${mediaOverlay};
        border-radius: ${radiusControl}px;
    }
    QProgressBar {
        background: ${mediaSurface};
        color: ${textSoft};
        border: ${borderWidth}px solid ${divider};
        border-radius: ${radiusTiny}px;
        min-height: ${mediaProgressHeight}px;
        text-align: center;
    }
    QProgressBar::chunk { background: ${mediaProgress}; border-radius: ${radiusSubtle}px; }
)";

const char mediaLibrary[] = R"(
    QWidget#mediaView, QListWidget#mediaGrid {
        background: ${mediaSurface};
        border: none;
    }
    QLineEdit#mediaSearch {
        background: ${cardSurface};
        color: ${textSoft};
        border: ${borderWidth}px solid ${mediaCardBorder};
        border-radius: ${radiusControl}px;
        padding: ${spaceTight}px ${spaceToastVertical}px;
    }
    QLineEdit#mediaSearch:focus {
        border-color: ${accent};
    }
    QLabel#mediaNotice {
        color: ${mediaTextMuted};
    }
)";

const char navigationList[] = R"(
    QListWidget {
        background: transparent;
        border: 0;
        border-right: ${borderWidth}px solid palette(midlight);
        outline: 0;
        padding: ${spaceSmall}px 0;
    }
)";

const char navigationSegments[] = R"(
    QPushButton {
        background: ${sectionSurface};
        color: ${selectionMarker};
        border: ${borderWidth}px solid ${segmentBorder};
        border-radius: 0;
    }
    QPushButton:hover { background: ${editorSurface}; }
    QPushButton:checked {
        background: ${controlHover};
        color: ${textSoft};
    }
    QPushButton:focus { border-color: ${segmentFocus}; }
    QPushButton#longTermMode { border-right: none; }
)";

const char rssSeparator[] = "background: ${separatorStrong}; border: none;";

const char searchBar[] = R"(
    QWidget#listSearchBar { border-bottom: ${borderWidth}px solid palette(midlight); }
    QLineEdit { background: transparent; border: 0; border-radius: 0; padding: 0; font-size: ${fontBody}px; }
)";

const char sidebarRail[] = R"(
    QWidget#sidebarToggleRail {
        background: ${panelSurface};
        border: none;
        border-right: ${borderWidth}px solid ${divider};
    }
    QWidget#sidebarToggleRail QToolButton {
        background: transparent;
        border: none;
    }
    QWidget#sidebarToggleRail QToolButton:hover {
        background: ${raisedSurface};
    }
)";

const char splitter[] = "QSplitter::handle { background: ${splitterFill}; }";

const char startLearning[] = R"(
    QPushButton { font-size: ${fontRowTitle}px; }
    QPushButton:enabled {
        background: palette(highlight);
        color: palette(highlighted-text);
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusButton}px;
    }
    QPushButton:hover:enabled, QPushButton:focus:enabled {
        border-color: palette(highlighted-text);
    }
)";

const char tabCloseButton[] = R"(
    QToolButton {
        background: transparent;
        border: none;
        border-radius: 0;
        padding: ${spaceTight}px;
    }
    QToolButton:hover {
        background: ${hoverStrong};
    }
    QToolButton:pressed {
        background: ${separatorStrong};
    }
)";

const char timePicker[] = R"(
    QToolButton, QLineEdit {
        color: ${text};
        background: ${raisedSurface};
        border: ${borderWidth}px solid ${separatorStrong};
        border-radius: ${radiusControl}px;
    }
    QToolButton:hover {
        background: ${hoverStrong};
    }
    QToolButton:checked {
        color: ${navigationSurface};
        background: ${controlSelected};
        border-color: ${controlSelected};
    }
    QToolButton:focus, QLineEdit:focus {
        border-color: ${text};
    }
    QToolButton#timeHour, QLineEdit, QLabel#timeSeparator {
        font-size: ${fontSectionHeading}px;
        font-weight: ${fontWeightEmphasis};
    }
)";

const char toast[] = R"(
    QLabel {
        color: ${textBright};
        background: ${toastSurface};
        border: ${borderWidth}px solid ${toastBorder};
        border-radius: ${radiusToast}px;
        padding: ${spaceToastVertical}px ${spaceLarge}px;
    }
)";

const char toolButtonWithoutMenuIndicator[] = "QToolButton::menu-indicator { image: none; }";

const char transparentListBackground[] = "QListWidget { background: transparent; }";

const char transparentScrollArea[] = "QScrollArea { background: transparent; }";

const char workspaceTabs[] = R"(
    QTabWidget#workspaceTabs {
        background: ${navigationSurface};
        border: none;
    }
    QTabWidget#workspaceTabs::pane {
        background: ${workspaceSurface};
        border: none;
    }
    QTabBar#workspaceTabBar {
        background: ${navigationSurface};
        border: none;
        font-family: "${uiFontFamily}";
        font-size: ${fontRowTitle}px;
        font-weight: ${fontWeightMedium};
        qproperty-drawBase: 0;
    }
    QTabBar#workspaceTabBar::tab {
        height: ${tabHeight}px;
        margin: 0;
        padding: 0 ${spaceSmall}px 0 ${spaceMedium}px;
        color: ${textMuted};
        background: ${navigationSurface};
        border: none;
        border-bottom: ${accentBorderWidth}px solid transparent;
        border-radius: 0;
    }
    QTabBar#workspaceTabBar::tab:hover {
        color: ${text};
        background: ${raisedSurface};
    }
    QTabBar#workspaceTabBar::tab:selected {
        color: ${text};
        background: ${navigationSelected};
        border-bottom-color: ${selectionMarker};
    }
    QTabBar#workspaceTabBar > QToolButton {
        color: ${text};
        background: ${navigationSurface};
        border: none;
    }
    QTabBar#workspaceTabBar > QToolButton:hover {
        background: ${raisedSurface};
    }
)";
}
