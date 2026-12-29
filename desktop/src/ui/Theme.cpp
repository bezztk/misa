#include "Theme.h"

#include <QHash>
#include <QRegularExpression>

namespace Theme {
namespace {
// Shared values for Qt stylesheets, widget geometry and custom painting.
const QHash<QString, QString> &tokens() {
    static const QHash<QString, QString> values{
        {"surfaceBase", "#1B1C22"},
        {"surfaceRaised", "#23242A"},
        {"surfaceInput", "#2A2B31"},
        {"textPrimary", "#F3F4F9"},
        {"textSecondary", "#B9BAC0"},
        {"textDisabled", "#95969C"},
        {"textOnAction", "#1B1C22"},
        {"borderSubtle", "#404148"},
        {"borderControl", "#5D5E65"},
        {"borderFocus", "#B7B8BF"},
        {"stateHover", "#32333A"},
        {"statePressed", "#3C3D44"},
        {"stateSelected", "#494A53"},
        {"primaryAction", "#D1D2D9"},
        {"primaryActionHover", "#E5E6EC"},
        {"primaryActionPressed", "#B7B8BF"},
        {"accent", "#7FA7E2"},
        {"iconDefault", "#FFFFFF"},
        {"dialogBackdrop", "#B4000000"},
        {"dialogBackdropDark", "#DC000000"},
        {"textCollectionDivider", "#35363C"},
        {"knowledgeLevelLow", "#A5A6AC"},
        {"knowledgeLevelHigh", "#F05252"},
        {"bookPaper", "#DCE3D6"},
        {"bookText", "#30382E"},
        {"bookSelection", "#D9D0C3"},
        {"bookHighlight", "#F0DDA0"},
        {"bookQuoteHighlight", "#C8DEEF"},
        {"bookPoemHighlight", "#CDE5C8"},
        {"bookScrollHandle", "#BBB2A4"},
        {"bookScrollHover", "#9F9587"},

        {"fontFamily", "Segoe UI"},
        {"fontCaption", "12"},
        {"fontBody", "14"},
        {"fontTitle", "16"},
        {"fontSection", "18"},
        {"fontHeading", "20"},
        {"fontDocumentSource", "13"},
        {"fontDocumentReading", "15"},
        {"fontDocumentTitle", "26"},
        {"fontDetailTitle", "30"},
        {"fontDocumentHeading", "22"},
        {"fontStudyAnswer", "26"},
        {"fontLongTermQuestion", "32"},
        {"fontLongTermAnswer", "22"},
        {"fontDisplay", "34"},
        {"fontStudyCount", "54"},
        {"fontWeightNormal", "400"},
        {"fontWeightMedium", "500"},
        {"fontWeightEmphasis", "600"},

        {"spaceTight", "2"},
        {"spaceXs", "4"},
        {"spaceSm", "8"},
        {"spaceMd", "12"},
        {"spaceLg", "16"},
        {"spaceXl", "24"},
        {"radiusSm", "2"},
        {"radiusMd", "4"},
        {"radiusLg", "8"},

        {"documentDirty", "#91ADC2"},
        {"success", "#66BB6A"},
        {"error", "#DC503C"},
        {"destructiveIcon", "#FF9F99"},
        {"warning", "#FBC02D"},
        {"partialSuccess", "#9CCC65"},
        {"info", "#64B5F6"},
        {"statusIdle", "#9D9EA4"},
        {"ratingBadgeHeight", "18"},
        {"ratingBadgeRowHeight", "22"},
        {"relationPreferredOrder", "#F2A65A"},
        {"statusInProgress", "#84B7EC"},
        {"statusCompleted", "#83C795"},
        {"pursuitTarget", "#D5BC80"},
        {"statusCancelled", "#E68484"},
        {"selfImageSurface", "#202127"},
        {"selfImageStrengthSurface", "#1D292A"},
        {"selfImageStrengthBorder", "#344748"},
        {"selfImageStrengthAccent", "#A4CEC4"},
        {"selfImageStrengthHover", "#263637"},
        {"selfImageWeaknessSurface", "#292124"},
        {"selfImageWeaknessBorder", "#4D3A3F"},
        {"selfImageWeaknessAccent", "#DCB0B5"},
        {"selfImageWeaknessHover", "#382A2F"},
        {"mediaInProgress", "#9DBFF2"},
        {"mediaCompleted", "#9DCCAE"},
        {"mediaWarning", "#E1BC84"},
        {"mediaCancelled", "#E0A29D"},
        {"watchedSurface", "#293831"},
        {"watchedHover", "#314139"},
        {"mediaProgressFill", "#3D5672"},
        {"ratingDisappointing", "#E8A0A0"},
        {"ratingWorthwhile", "#A4C6EE"},
        {"ratingOutstanding", "#DBBBFF"},
        {"trackMissingMetadata", "#E4AB7C"},
        {"trackUncertainGenre", "#DFCA81"},
        {"ideaTitleText", "rgba(243, 244, 249, 230)"},
        {"ideaInitial", "rgba(170, 184, 204, 55)"},
        {"ideaExploration", "rgba(195, 174, 216, 55)"},
        {"ideaDevelopment", "rgba(216, 190, 145, 55)"},
        {"ideaCompleted", "rgba(168, 197, 176, 55)"},
        {"calendarRoutineSurface", "#344934"},
        {"calendarReminder", "#D39A55"},
        {"calendarRoutineAccent", "#819D78"},
        {"calendarEntryAccent", "#7799B3"},
        {"flashcardSessionSurface", "#46334F"},
        {"flashcardSessionAccent", "#D6AFE9"},
        {"calendarCurrentTime", "#D27B5E"},
        {"calendarTodaySurface", "#252E35"},
        {"calendarMinorGrid", "#292A30"},
        {"mediaScrim", "#96000000"},

        {"navigationListWidth", "300"},
        {"actionMenuWidth", "300"},
        {"menuRowHeight", "36"},
        {"comboArrowWidth", "32"},
        {"navigationCardHeight", "54"},
        {"compactNavigationWidth", "48"},
        {"compactNavigationRowHeight", "44"},
        {"chromeBarHeight", "34"},
        {"chromeWindowButtonWidth", "46"},
        {"tabHeight", "37"},
        {"sidebarIconWidth", "26"},
        {"tabIconSourceSize", "32"},
        {"dateTimeFieldHeight", "36"},
        {"documentToolbarHeight", "32"},
        {"documentToolbarButtonHeight", "24"},
        {"documentSectionHeight", "36"},
        {"documentDetailRowHeight", "28"},
        {"documentDetailsWidth", "380"},
        {"documentDetailsMinWidth", "220"},
        {"documentPaneMinWidth", "80"},
        {"documentReadingWidth", "1000"},
        {"documentReadingLineHeight", "23"},
        {"documentStatusHeight", "26"},
        {"scrollbarWidth", "10"},
        {"scrollbarHandleMinHeight", "28"},
        {"mediaProgressHeight", "15"},
        {"mediaTitleSize", "44"},
        {"learningCardWidth", "912"},
        {"learningProgressHeight", "4"},
        {"learningProgressMinWidth", "48"},
        {"learningProgressMaxWidth", "144"},
        {"dialogMinWidth", "460"},
        {"formFieldHeight", "38"},
        {"compactFieldHeight", "32"},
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

QColor ratingBadgeBackground(const int level) {
    static const QColor colors[]{
        QColor("#48494F"), QColor("#68592E"), QColor("#EFC449"),
        QColor("#EB963F"), QColor("#DD6748"), QColor("#B51A48")
    };
    return colors[level - 1];
}

QColor ratingBadgeText(const int level) {
    return color(level >= 3 && level <= 5 ? "textOnAction" : "textPrimary");
}

int metric(const char *name) {
    return value(name).toInt();
}

QPalette applicationPalette(QPalette palette) {
    const QColor base = color("surfaceBase");
    palette.setColor(QPalette::Window, base);
    palette.setColor(QPalette::Base, base);

    const QColor raised = color("surfaceRaised");
    palette.setColor(QPalette::Button, raised);
    palette.setColor(QPalette::AlternateBase, raised);
    palette.setColor(QPalette::ToolTipBase, raised);

    const QColor text = color("textPrimary");
    palette.setColor(QPalette::WindowText, text);
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::ToolTipText, text);
    palette.setColor(QPalette::HighlightedText, text);
    palette.setColor(QPalette::PlaceholderText, color("textSecondary"));
    palette.setColor(QPalette::Mid, color("borderControl"));
    palette.setColor(QPalette::Midlight, color("borderSubtle"));
    const QColor selection = color("stateSelected");
    palette.setColor(QPalette::Highlight, selection);
    palette.setColor(QPalette::Accent, selection);

    const QColor accent = color("accent");
    palette.setColor(QPalette::Link, accent);
    palette.setColor(QPalette::LinkVisited, accent);

    const QColor disabled = color("textDisabled");
    palette.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
    palette.setColor(QPalette::Disabled, QPalette::Text, disabled);
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
    palette.setColor(QPalette::Disabled, QPalette::PlaceholderText, disabled);
    return palette;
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
    background: ${calendarCurrentTime}; color: ${textOnAction}; padding: ${borderWidth}px ${spaceXs}px; font-size: ${fontCaption}px; font-weight: ${fontWeightEmphasis};
)";

const char calendarCurrentTimeLine[] = "background: ${calendarCurrentTime};";

const char calendarDateLabel[] = "color: ${textPrimary}; font-size: ${fontTitle}px; font-weight: ${fontWeightEmphasis};";

const char calendarEntrySeparator[] = "background: ${borderSubtle};";

const char calendarEntryTitle[] = "font-size: ${fontCaption}px;";

const char calendarMonthDay[] = R"(
    QToolButton { color: %1; background: transparent; border: ${borderWidth}px solid transparent; }
    QToolButton:hover { background: ${stateHover}; }
    QToolButton:focus { border-color: ${borderFocus}; }
)";

const char bookReader[] = R"(
    QWidget#bookReadingPane, QTextBrowser#bookText {
        background: ${bookPaper};
    }
    QTextBrowser#bookText {
        color: ${bookText};
        selection-color: ${bookText};
        selection-background-color: ${bookSelection};
        border: none;
    }
    QLabel#bookStatus {
        color: ${bookText};
        padding: ${spaceXl}px;
    }
    QWidget#bookReaderToolbar {
        background: ${surfaceRaised};
        border-bottom: ${borderWidth}px solid ${borderSubtle};
    }
    QTreeView#bookChapters {
        background: ${surfaceRaised};
        color: ${textSecondary};
        border: none;
        border-right: ${borderWidth}px solid ${borderSubtle};
        outline: none;
    }
    QTreeView#bookChapters::item {
        padding: ${spaceSm}px ${spaceMd}px;
    }
    QTreeView#bookChapters::item:hover {
        background: ${stateHover};
        color: ${textPrimary};
    }
    QTreeView#bookChapters::item:selected {
        background: ${stateSelected};
        color: ${textPrimary};
    }
    QToolButton#bookReaderButton {
        background: transparent;
        border: ${borderWidth}px solid transparent;
        padding: 0;
    }
    QToolButton#bookReaderButton:hover:enabled {
        background: ${stateHover};
    }
    QToolButton#bookReaderButton:checked, QToolButton#bookReaderButton:pressed {
        background: ${stateSelected};
    }
    QToolButton#bookReaderButton:focus {
        border-color: ${borderFocus};
    }
    QScrollBar:vertical {
        width: 8px;
        margin: 0;
        background: transparent;
    }
    QScrollBar::handle:vertical {
        margin: 0 2px;
        min-height: ${scrollbarHandleMinHeight}px;
        background: ${borderControl};
    }
    QScrollBar::handle:vertical:hover {
        background: ${textDisabled};
    }
    QTextBrowser#bookText QScrollBar {
        background: ${bookPaper};
    }
    QTextBrowser#bookText QScrollBar:horizontal {
        height: 8px;
        margin: 0;
    }
    QTextBrowser#bookText QScrollBar::handle {
        background: ${bookScrollHandle};
    }
    QTextBrowser#bookText QScrollBar::handle:horizontal {
        margin: 2px 0;
        min-width: ${scrollbarHandleMinHeight}px;
    }
    QTextBrowser#bookText QScrollBar::handle:hover {
        background: ${bookScrollHover};
    }
    QTextBrowser#bookText QScrollBar::handle:disabled {
        background: transparent;
    }
    QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
        height: 0;
        background: transparent;
    }
    QTextBrowser#bookText QScrollBar::add-line:horizontal,
    QTextBrowser#bookText QScrollBar::sub-line:horizontal {
        width: 0;
        background: transparent;
    }
    QScrollBar::add-page, QScrollBar::sub-page {
        background: transparent;
    }
)";

const char calendarMonthHeading[] = "background: ${surfaceRaised}; color: ${textSecondary};";

const char calendarPastHeading[] = "font-size: ${fontBody}px; color: ${textSecondary};";

const char calendarTodayHeading[] = "background: ${calendarTodaySurface}; color: ${textPrimary}; border-left: ${borderWidth}px solid ${borderSubtle};";

const char calendarToolButton[] = R"(
    QToolButton {
        background: ${surfaceRaised};
        color: ${textPrimary};
        border: ${borderWidth}px solid ${borderSubtle};
        border-radius: 0;
        padding: 0 ${spaceSm}px;
    }
    QToolButton:hover { background: ${stateHover}; }
    QToolButton:pressed { background: ${statePressed}; }
    QToolButton:checked { background: ${stateSelected}; }
    QToolButton:focus { border-color: ${borderFocus}; }
    QToolButton[joinedToNext="true"] { border-right: none; }
)";

const char calendarUpcomingHeading[] = "font-size: ${fontTitle}px;";

const char calendarWeekSurface[] = "background: ${surfaceRaised};";

const char calendarWeekdayHeading[] = "background: ${surfaceRaised}; color: ${textSecondary}; border-left: ${borderWidth}px solid ${borderSubtle};";

const char chromeBar[] = R"(
    QWidget#chromeBar {
        background: ${surfaceBase};
        border-bottom: ${borderWidth}px solid ${borderSubtle};
    }
    QWidget#chromeBar QToolButton {
        background: transparent;
        border: none;
        padding: 0;
    }
    QWidget#chromeBar QToolButton:hover { background: ${stateHover}; }
    QWidget#chromeBar QToolButton:pressed { background: ${statePressed}; }
    QWidget#chromeBar QToolButton#chromeCloseButton:hover { background: ${error}; }
)";

const char comboPopup[] = "QAbstractItemView { background: ${surfaceRaised}; border: ${borderWidth}px solid ${borderControl}; border-radius: 0; }";

const char comments[] = R"(
    QDialog#commentsDialog, QWidget#commentFeed {
        background: ${surfaceBase};
    }
    QWidget#commentRow {
        background: ${surfaceInput};
        border-radius: ${radiusLg}px;
    }
    QLabel#commentBody {
        color: ${textPrimary};
        font-size: ${fontBody}px;
    }
    QLabel#commentTime, QLabel#commentDate, QLabel#commentEmpty {
        color: ${textSecondary};
    }
    QLabel#commentTime {
        font-size: ${fontCaption}px;
    }
    QLabel#commentDate {
        font-size: ${fontCaption}px;
    }
    QFrame#commentDivider {
        background: ${borderSubtle};
    }
    QToolButton#commentMenu {
        color: transparent;
        background: transparent;
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusMd}px;
        font-size: ${fontTitle}px;
        font-weight: ${fontWeightEmphasis};
    }
    QToolButton#commentMenu[hovered="true"], QToolButton#commentMenu:focus {
        color: ${textSecondary};
    }
    QToolButton#commentMenu:hover {
        background: ${borderSubtle};
    }
    QToolButton#commentMenu:focus {
        border-color: ${borderFocus};
    }
    QToolButton#commentMenu::menu-indicator {
        image: none;
    }
    QPlainTextEdit#commentInput {
        background: ${surfaceInput};
        color: ${textPrimary};
        selection-background-color: ${stateSelected};
        selection-color: ${textPrimary};
        border: ${borderWidth}px solid ${borderControl};
        border-radius: ${radiusMd}px;
        font-size: ${fontBody}px;
    }
    QPlainTextEdit#commentInput:focus {
        border-color: ${borderFocus};
    }
    QPushButton#commentSubmit {
        background: ${primaryAction};
        color: ${textOnAction};
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusMd}px;
        padding: ${spaceSm}px ${spaceMd}px;
        font-weight: ${fontWeightEmphasis};
    }
    QPushButton#commentSubmit:hover {
        background: ${primaryActionHover};
    }
    QPushButton#commentSubmit:focus {
        border-color: ${borderFocus};
    }
    QPushButton#commentSubmit:pressed { background: ${primaryActionPressed}; }
    QPushButton#commentSubmit:disabled {
        background: ${surfaceRaised};
        color: ${textDisabled};
    }
)";

const char contextSections[] = R"(
    QFrame#contextHeader, QFrame#contextGoalHeader {
        background: ${surfaceRaised};
        border-radius: 0;
    }
    QLabel#contextGoalDescription { color: ${textSecondary}; }
    QLabel#contextGoalDeadline { color: ${destructiveIcon}; }
    QLabel#contextHeaderDetail { color: ${textSecondary}; }
    QToolButton {
        background: transparent;
        border: ${borderWidth}px solid transparent;
        border-radius: 0;
    }
    QToolButton:hover { background: ${stateHover}; }
    QToolButton:focus { border-color: ${borderFocus}; }
    QToolButton::menu-indicator { image: none; }
)";

const char datePicker[] = R"(
    QCalendarWidget QWidget#qt_calendar_navigationbar {
        background: ${surfaceRaised};
    }
    QCalendarWidget QToolButton {
        color: ${textPrimary};
        background: transparent;
    }
    QCalendarWidget QToolButton:hover {
        background: ${stateHover};
    }
    QCalendarWidget QAbstractItemView {
        background: ${surfaceRaised};
        selection-background-color: ${stateSelected};
        selection-color: ${textPrimary};
    }
)";

const char dateTimeButton[] = R"(
    QPushButton#dateTimeField {
        min-height: ${dateTimeFieldHeight}px;
        padding: 0 ${spaceMd}px;
        text-align: left;
        font-family: "${fontFamily}";
        font-size: ${fontBody}px;
        font-weight: ${fontWeightMedium};
        color: ${textPrimary};
        background: ${surfaceInput};
        border: ${borderWidth}px solid ${borderControl};
        border-radius: 0;
    }
    QPushButton#dateTimeField:hover {
        background: ${stateHover};
    }
    QPushButton#dateTimeField:pressed {
        background: ${statePressed};
    }
    QPushButton#dateTimeField:focus {
        border-color: ${borderFocus};
    }
)";

const char dateTimePreview[] = "color: ${textPrimary}; background: ${surfaceRaised}; padding: ${spaceSm}px ${spaceMd}px;";

const char documentPanel[] = R"(
    QWidget#documentEditorPanel {
        background: palette(base);
    }
    QWidget#documentEditor {
        background: palette(base);
        border: none;
    }
    QWidget#documentToolbar, QWidget#documentMetadataBar {
        background: ${surfaceRaised};
    }
    QWidget#documentToolbar {
        border-bottom: ${borderWidth}px solid ${borderSubtle};
    }
    QWidget#documentMetadataBar {
        border-top: ${borderWidth}px solid ${borderSubtle};
    }
    QPushButton#documentEditMode {
        padding: 0 ${spaceSm}px;
        font-size: ${fontCaption}px;
    }
    QWidget#documentToolbar QToolButton {
        padding: 0;
        background: transparent;
        border: ${borderWidth}px solid transparent;
    }
    QWidget#documentToolbar QToolButton:hover { background: ${stateHover}; }
    QWidget#documentToolbar QToolButton:focus { border-color: ${borderFocus}; }
)";

const char domainSidebar[] = R"(
    QWidget#sidebarPanel, QWidget#sidebarContent,
    QWidget#taskPanel, QWidget#sourcesPanel,
    QScrollArea#sidebarScrollArea {
        background: ${surfaceBase};
        border: none;
    }
    QWidget#sidebarSectionHeader {
        background: ${surfaceRaised};
        border: ${borderWidth}px solid transparent;
        border-bottom: ${borderWidth}px solid ${borderSubtle};
    }
    QLabel#sidebarSectionTitle {
        background: transparent;
        color: ${textPrimary};
        font-size: ${fontBody}px;
        font-weight: ${fontWeightEmphasis};
    }
    QLabel#sidebarSectionCount {
        background: transparent;
        font-size: ${fontCaption}px;
        color: ${textSecondary};
    }
    QListView#taskList, QListView#nodeSourceList {
        background: ${surfaceBase};
        border: none;
        outline: none;
    }
    QListView#taskList::item, QListView#nodeSourceList::item {
        border: none;
        padding: ${spaceTight}px ${spaceXs}px;
    }
    QListView#taskList::item:hover, QListView#nodeSourceList::item:hover {
        background: ${stateHover};
    }
    QListView#taskList::item:selected, QListView#nodeSourceList::item:selected {
        background: ${stateSelected};
        color: ${textPrimary};
    }
    QScrollBar:vertical {
        width: ${scrollbarWidth}px;
        background: ${surfaceBase};
        margin: 0;
    }
    QScrollBar::handle:vertical {
        min-height: ${scrollbarHandleMinHeight}px;
        margin: ${spaceTight}px;
        background: ${borderControl};
        border-radius: ${radiusSm}px;
    }
    QScrollBar::handle:vertical:hover {
        background: ${borderControl};
    }
    QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
    QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
        height: 0;
        background: transparent;
    }
)";

const char domainSidebarViewport[] = "QWidget#qt_scrollarea_viewport { background: ${surfaceBase}; }";

const char domainView[] = R"(
    QWidget#domainView {
        background: palette(base);
    }
    QTreeView#domainTree {
        background: palette(base);
        border: none;
        outline: none;
    }
    QTreeView::item {
        padding: ${spaceTight}px ${spaceXs}px;
    }
    QTreeView::item:hover {
        background: ${stateHover};
    }
    QTreeView::item:selected {
        background: ${stateSelected};
    }
    QTreeView#domainTree[navigationMode="true"] {
        background: transparent;
    }
    QTreeView#domainTree[navigationMode="true"]::item:hover {
        background: ${stateHover};
    }
    QTreeView#domainTree[navigationMode="true"]::item:selected {
        background: ${stateSelected};
    }
)";

const char flatList[] = "QListWidget { background: transparent; border: 0; outline: 0; }";

const char flatToolButton[] = "QToolButton { border: none; padding: 0; margin: 0; }";

const char numberPicker[] = R"(
    QWidget#numberPicker {
        background: ${surfaceInput};
        border: ${borderWidth}px solid ${borderControl};
        border-radius: 0;
    }
    QLineEdit#numberPickerInput {
        background: transparent;
        color: ${textPrimary};
        border: ${borderWidth}px solid transparent;
        border-radius: 0;
        padding: 0;
        font-family: "${fontFamily}";
        font-size: ${fontBody}px;
        selection-background-color: ${stateSelected};
    }
    QLineEdit#numberPickerInput:focus { border-color: ${borderFocus}; }
    QWidget#numberPicker QToolButton {
        color: ${textSecondary};
        background: transparent;
        border: 0;
        border-left: ${borderWidth}px solid ${borderControl};
        border-radius: 0;
        padding: 0;
    }
    QWidget#numberPicker QToolButton[lowerStep="true"] { border-top: ${borderWidth}px solid ${borderControl}; }
    QWidget#numberPicker QToolButton:enabled:hover { background: ${stateHover}; color: ${textPrimary}; }
    QWidget#numberPicker QToolButton:enabled:pressed { background: ${statePressed}; }
    QLineEdit#numberPickerInput:disabled, QWidget#numberPicker QToolButton:disabled { color: ${textDisabled}; }
)";

const char formDialog[] = R"(
    QLabel[formLabel="true"] {
        color: ${textSecondary};
        font-family: "${fontFamily}";
        font-size: ${fontCaption}px;
        font-weight: ${fontWeightMedium};
    }
    QLineEdit[formField="true"], QPlainTextEdit[formField="true"], QTextEdit[formField="true"] {
        background: ${surfaceInput};
        color: ${textPrimary};
        border: ${borderWidth}px solid ${borderControl};
        border-radius: 0;
        padding: ${spaceSm}px ${spaceMd}px;
        font-family: "${fontFamily}";
        font-size: ${fontBody}px;
        selection-background-color: ${stateSelected};
        selection-color: ${textPrimary};
    }
    QLineEdit[formField="true"] { padding: 0 ${spaceMd}px; }
    QLineEdit[formField="true"]:focus, QPlainTextEdit[formField="true"]:focus,
    QTextEdit[formField="true"]:focus { border-color: ${borderFocus}; }
    QFrame#formDialogFooter { border-top: ${borderWidth}px solid ${borderSubtle}; }
    QDialogButtonBox#formDialogActions { button-layout: 3; }
    QPushButton[formAction="true"] {
        min-height: ${formActionHeight}px;
        min-width: ${formActionWidth}px;
        padding: 0 ${spaceLg}px;
        font-family: "${fontFamily}";
        font-size: ${fontBody}px;
        font-weight: ${fontWeightMedium};
        color: ${textPrimary};
        background: transparent;
        border: ${borderWidth}px solid ${borderControl};
        border-radius: 0;
    }
    QPushButton[formAction="true"]:hover { background: ${stateHover}; }
    QPushButton[formAction="true"]:pressed { background: ${statePressed}; }
    QPushButton[formPrimary="true"] {
        min-width: ${formPrimaryWidth}px;
        color: ${textOnAction};
        background: ${primaryAction};
        border-color: ${primaryAction};
    }
    QPushButton[formPrimary="true"]:hover { background: ${primaryActionHover}; }
    QPushButton[formPrimary="true"]:pressed { background: ${primaryActionPressed}; }
    QPushButton[formAction="true"]:focus { border-color: ${borderFocus}; }
    QPushButton[formAction="true"]:disabled {
        color: ${textDisabled};
        background: transparent;
        border-color: ${borderSubtle};
    }
    QToolButton[formRemove="true"] {
        background: transparent;
        border: ${borderWidth}px solid ${borderControl};
        border-radius: 0;
    }
    QToolButton[formRemove="true"]:enabled:hover { background: ${stateHover}; }
    QToolButton[formRemove="true"]:enabled:pressed { background: ${statePressed}; }
    QToolButton[formRemove="true"]:focus { border-color: ${borderFocus}; }
    QToolButton[formRemove="true"]:disabled { border-color: ${borderSubtle}; }
)";

const char ideaPhases[] = R"(
    QFrame#ideaPhaseHeader[phaseId="1"] { background: ${ideaInitial}; }
    QFrame#ideaPhaseHeader[phaseId="2"] { background: ${ideaExploration}; }
    QFrame#ideaPhaseHeader[phaseId="3"] { background: ${ideaDevelopment}; }
    QFrame#ideaPhaseHeader[phaseId="5"] { background: ${ideaCompleted}; }
    QLabel#ideaPhaseDescription {
        color: ${textPrimary};
        font-size: ${fontSection}px;
        font-weight: ${fontWeightMedium};
    }
    QLabel#ideaPhaseCount {
        color: ${textSecondary};
        font-size: ${fontBody}px;
    }
    QFrame#ideaSeparator {
        background: ${textCollectionDivider};
    }
    QAbstractButton#ideaRow:hover, QAbstractButton#ideaRow:focus {
        background: ${stateHover};
    }
    QAbstractButton#ideaRow[linkedIdea="true"] { background: ${stateSelected}; }
    QLabel#ideaTitle { color: ${ideaTitleText}; }
    QLabel#ideaDescription {
        color: ${textSecondary};
        font-size: ${fontBody}px;
    }
    QLabel#ideaDate, QLabel#ideaCommentCount, QLabel#ideaMetadataSeparator {
        color: ${textSecondary};
        font-size: ${fontCaption}px;
    }
)";

const char learningAnswer[] = "font-size: ${fontStudyAnswer}px;";

const char learningCountdown[] = "font-size: ${fontHeading}px;";

const char learningHint[] = "font-size: ${fontSection}px; color: ${textSecondary};";

const char learningProgress[] = R"(
    QProgressBar {
        background: ${surfaceInput};
        border: none;
        border-radius: ${radiusSm}px;
    }
    QProgressBar::chunk {
        background: ${accent};
        border-radius: ${radiusSm}px;
    }
)";

const char learningQuestion[] = "font-size: ${fontDisplay}px; font-weight: ${fontWeightEmphasis};";

const char learningSession[] = R"(
    QLabel#learningDueCount { font-size: ${fontStudyCount}px; font-weight: ${fontWeightEmphasis}; }
    QLabel#learningDueCaption { font-size: ${fontTitle}px; color: ${textSecondary}; }
    QLabel#learningMutedText { color: ${textSecondary}; }
    QFrame#learningQueuePanel { background: ${surfaceRaised}; border-left: ${borderWidth}px solid ${borderSubtle}; }
    QLabel[learningPanelHeading="true"] { font-size: ${fontSection}px; font-weight: ${fontWeightEmphasis}; }
    QListWidget#learningQueue, QTreeWidget#learningUpcoming { background: transparent; outline: 0; }
    QListWidget#learningQueue::item, QTreeWidget#learningUpcoming::item { padding: ${spaceXs}px ${spaceSm}px; }
    QAbstractButton[learningAction="true"] {
        background: ${surfaceRaised};
        color: ${textPrimary};
        border: ${borderWidth}px solid ${borderControl};
        border-radius: 0;
        padding: 0 ${spaceMd}px;
    }
    QAbstractButton[learningAction="true"]:enabled:hover { background: ${stateHover}; }
    QAbstractButton[learningAction="true"]:enabled:pressed { background: ${statePressed}; }
    QAbstractButton[learningAction="true"]:focus { border-color: ${borderFocus}; }
    QAbstractButton[learningAction="true"]:disabled { color: ${textDisabled}; border-color: ${borderSubtle}; }
    QPushButton#learningStart { font-size: ${fontTitle}px; }
    QPushButton#learningEnd { font-size: ${fontBody}px; }
    QLabel#learningQuestion { font-size: ${fontLongTermQuestion}px; font-weight: ${fontWeightEmphasis}; }
    QLabel#learningHint { font-size: ${fontSection}px; color: ${textSecondary}; }
    QLabel#learningAnswer { font-size: ${fontLongTermAnswer}px; }
    QScrollArea#learningCardScroll { background: transparent; }
)";

const char learningSetTitle[] = "font-size: ${fontHeading}px; font-weight: ${fontWeightEmphasis};";

const char learningSets[] = R"(
    QListWidget#shortTermSetsGrid { background: palette(window); }
    QFrame#shortTermSetCard {
        background: transparent;
        border: ${borderWidth}px solid ${borderSubtle};
        border-radius: 0;
    }
    QProgressBar#shortTermSetProgress {
        background: ${surfaceInput};
        border: none;
        border-radius: 0;
    }
    QProgressBar#shortTermSetProgress::chunk {
        background: ${accent};
        border-radius: 0;
    }
)";

const char learningTable[] = R"(
    QTableWidget {
        outline: 0;
        selection-background-color: ${stateSelected};
        selection-color: ${textPrimary};
    }
    QTableWidget::item:selected {
        background: ${stateSelected};
        color: ${textPrimary};
        border: none;
        border-radius: 0;
    }
)";

const char mainNavigation[] = R"(
    NavigationSidebar {
        background: ${surfaceRaised};
        border: none;
        border-right: ${borderWidth}px solid ${borderControl};
    }
    QScrollArea#navigationScrollArea,
    QWidget#navigationCardContainer {
        background: ${surfaceRaised};
    }
    QFrame#navigationGroupSeparator {
        background: ${borderSubtle};
        border: none;
    }
    QAbstractButton#navigationCard {
        background: transparent;
        border: ${borderWidth}px solid transparent;
    }
    QAbstractButton#navigationCard:focus {
        border-color: ${borderFocus};
    }
    QAbstractButton#navigationCard:hover {
        background: ${stateHover};
    }
    QAbstractButton#navigationCard[active="true"] {
        background: ${stateSelected};
    }
    QWidget#navigationCardText,
    QLabel#navigationCardIcon,
    QLabel#navigationCardTitle,
    QLabel#navigationCardSubtext {
        background: transparent;
        border: none;
    }
    QLabel#navigationCardTitle {
        color: ${textPrimary};
        font-family: "${fontFamily}";
        font-size: ${fontTitle}px;
        font-weight: ${fontWeightMedium};
    }
    QLabel#navigationCardSubtext {
        color: ${textSecondary};
        font-size: ${fontCaption}px;
    }
)";

const char mediaDetail[] = R"(
    QWidget#mediaDetailContent { background: ${surfaceBase}; }
    QLabel#mediaDetailTitle { color: ${textPrimary}; font-size: ${mediaTitleSize}px; font-weight: ${fontWeightEmphasis}; }
    QLabel#mediaDetailTitle[compact="true"] { font-size: ${fontDisplay}px; }
    QLabel#mediaSectionTitle { color: ${textPrimary}; font-size: ${fontSection}px; font-weight: ${fontWeightEmphasis}; }
    QLabel#mediaSeasonTitle { color: ${textPrimary}; font-size: ${fontTitle}px; font-weight: ${fontWeightEmphasis}; }
    QLabel#mediaEpisodeTitle { color: ${textPrimary}; font-size: ${fontBody}px; font-weight: ${fontWeightEmphasis}; }
    QLabel#mediaMutedText { color: ${textSecondary}; }
    QLabel#mediaFieldLabel, QLabel#mediaEpisodeFacts, QLabel#mediaWatchedAt {
        color: ${textSecondary};
        font-size: ${fontCaption}px;
    }
    QLabel#mediaEpisodeNumber {
        color: ${textSecondary};
        font-size: ${fontCaption}px;
        font-weight: ${fontWeightEmphasis};
        padding-top: ${spaceTight}px;
    }
    QWidget#mediaHeroDescription QLabel { font-size: ${fontBody}px; }
    QWidget#mediaEpisodeDescription QLabel { color: ${textSecondary}; }
    QLabel#mediaTmdbRating {
        color: ${mediaWarning};
        font-size: ${fontTitle}px;
        font-weight: ${fontWeightEmphasis};
    }
    QLabel#mediaKeyword, QLabel#mediaGenre {
        background: ${surfaceRaised};
        color: ${textSecondary};
        border-radius: ${radiusMd}px;
        font-size: ${fontCaption}px;
        padding: ${spaceXs}px ${spaceSm}px;
    }
    QLabel#mediaGenre { background: ${mediaScrim}; color: ${textPrimary}; }
    QWidget#mediaActionBar { border-bottom: ${borderWidth}px solid ${borderSubtle}; }
    QWidget#mediaColumnDivider { background: ${surfaceInput}; }
    QFrame#mediaSeason, QFrame#mediaEpisode { background: transparent; border: none; }
    QFrame#mediaSeason[separated="true"] {
        border-top: ${borderWidth}px solid ${surfaceInput};
        margin-top: 3px;
        padding-top: 3px;
    }
    QFrame#mediaEpisode { border-radius: ${radiusMd}px; }
    QFrame#mediaEpisode:hover { background: ${stateHover}; }
    QFrame#mediaEpisode[watched="true"] { background: ${watchedSurface}; }
    QFrame#mediaEpisode[watched="true"]:hover { background: ${watchedHover}; }
    QPushButton#mediaTrailer, QToolButton#mediaNoteButton {
        background: ${surfaceRaised};
        color: ${textPrimary};
        border: ${borderWidth}px solid ${borderControl};
        border-radius: ${radiusMd}px;
        padding: ${spaceSm}px ${spaceMd}px;
    }
    QToolButton#mediaNoteButton { padding: 0; }
    QToolButton#mediaDetailBack, QToolButton#mediaSeasonToggle, QToolButton#mediaSeasonMarkWatched,
    QToolButton#mediaEpisodeWatchedButton {
        background: transparent;
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusMd}px;
        padding: ${spaceSm}px;
    }
    QToolButton#mediaSeasonToggle, QToolButton#mediaSeasonMarkWatched { padding: ${spaceXs}px; }
    QToolButton#mediaDetailBack { background: ${mediaScrim}; }
    QPushButton#mediaTrailer:hover, QToolButton#mediaNoteButton:hover,
    QToolButton#mediaDetailBack:hover, QToolButton#mediaSeasonToggle:hover,
    QToolButton#mediaSeasonMarkWatched:enabled:hover,
    QToolButton#mediaEpisodeWatchedButton:hover { background: ${stateSelected}; }
    QPushButton#mediaTrailer:focus, QToolButton#mediaNoteButton:focus,
    QToolButton#mediaDetailBack:focus, QToolButton#mediaSeasonToggle:focus,
    QToolButton#mediaSeasonMarkWatched:focus,
    QToolButton#mediaEpisodeWatchedButton:focus { border-color: ${borderFocus}; }
    QProgressBar#mediaRegularProgress, QProgressBar#mediaSeasonProgress {
        background: ${surfaceBase};
        color: ${textPrimary};
        border: ${borderWidth}px solid ${borderSubtle};
        border-radius: ${radiusSm}px;
        min-height: ${mediaProgressHeight}px;
        text-align: center;
    }
    QProgressBar#mediaRegularProgress { min-height: ${spaceXl}px; }
    QProgressBar#mediaSeasonProgress { font-size: ${fontCaption}px; }
    QProgressBar#mediaRegularProgress::chunk, QProgressBar#mediaSeasonProgress::chunk {
        background: ${mediaProgressFill};
        border-radius: ${radiusSm}px;
    }
)";

const char mediaLibrary[] = R"(
    QWidget#mediaView, QListWidget#coverCardGrid {
        background: ${surfaceBase};
        border: none;
    }
    QLabel#mediaNotice, QLabel#mediaVisibleCount {
        color: ${textSecondary};
    }
)";

const char navigationList[] = R"(
    QListWidget {
        background: transparent;
        border: 0;
        border-right: ${borderWidth}px solid ${borderSubtle};
        outline: 0;
        padding: ${spaceSm}px 0;
    }
)";

const char galleryNavigation[] = R"(
    QScrollArea#galleryNavigation { background: transparent; }
    QWidget#galleryNavigationDivider { background: ${borderSubtle}; }
    QScrollArea#galleryNavigation QPushButton {
        background: transparent;
        color: ${textSecondary};
        border: none;
        border-bottom: ${accentBorderWidth}px solid transparent;
        border-radius: 0;
        padding: 0 ${spaceLg}px;
        font-size: ${fontBody}px;
    }
    QScrollArea#galleryNavigation QPushButton:hover {
        background: ${surfaceRaised};
        color: ${textPrimary};
    }
    QScrollArea#galleryNavigation QPushButton:focus {
        color: ${textPrimary};
        border-bottom-color: ${borderControl};
    }
    QScrollArea#galleryNavigation QPushButton:checked {
        color: ${textPrimary};
        border-bottom-color: ${borderFocus};
    }
    QScrollArea#galleryNavigation QScrollBar:horizontal {
        background: transparent;
        height: 3px;
        margin: 0 ${spaceSm}px;
    }
    QScrollArea#galleryNavigation QScrollBar::handle:horizontal {
        background: ${borderSubtle};
        border-radius: 1px;
        min-width: ${scrollbarHandleMinHeight}px;
    }
    QScrollArea#galleryNavigation QScrollBar::handle:horizontal:hover { background: ${borderControl}; }
    QScrollArea#galleryNavigation QScrollBar::add-line:horizontal,
    QScrollArea#galleryNavigation QScrollBar::sub-line:horizontal,
    QScrollArea#galleryNavigation QScrollBar::add-page:horizontal,
    QScrollArea#galleryNavigation QScrollBar::sub-page:horizontal { background: transparent; width: 0; }
)";

const char navigationSegments[] = R"(
    QPushButton {
        background: ${surfaceRaised};
        color: ${textSecondary};
        border: ${borderWidth}px solid ${borderSubtle};
        border-radius: 0;
    }
    QPushButton:hover { background: ${stateHover}; }
    QPushButton:checked {
        background: ${stateSelected};
        color: ${textPrimary};
    }
    QPushButton:focus { border-color: ${borderFocus}; }
    QPushButton[firstSegment="true"] { border-right: none; }
)";

const char rssSeparator[] = "background: ${borderControl}; border: none;";

const char scrollViewerButton[] = R"(
    QToolButton { background: transparent; color: ${textSecondary}; border: none; padding: 0; margin: 0; }
    QToolButton:hover:enabled { background: ${stateHover}; color: ${textPrimary}; }
    QToolButton:pressed { background: ${statePressed}; }
    QToolButton:disabled { color: ${textDisabled}; }
)";

const char searchField[] = R"(
    QLineEdit {
        background: ${surfaceInput};
        color: ${textPrimary};
        border: ${borderWidth}px solid ${borderControl};
        border-radius: 0;
        padding: 0 ${spaceSm}px;
        font-size: ${fontBody}px;
    }
    QLineEdit:focus { border-color: ${borderFocus}; }
)";

const char selfImage[] = R"(
    QFrame#selfImagePanel {
        background: ${selfImageSurface};
        border: ${borderWidth}px solid ${borderSubtle};
        border-radius: ${radiusSm}px;
    }
    QFrame#selfImagePanel[tone="strength"] {
        background: ${selfImageStrengthSurface};
        border-color: ${selfImageStrengthBorder};
    }
    QFrame#selfImagePanel[tone="weakness"] {
        background: ${selfImageWeaknessSurface};
        border-color: ${selfImageWeaknessBorder};
    }
    QFrame#selfImageEntry {
        background: transparent;
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusSm}px;
    }
    QFrame#selfImageEntry[appearance="chip"] {
        background: ${selfImageSurface};
        border-color: ${borderSubtle};
    }
    QFrame#selfImageEntry:hover { background: ${stateHover}; }
    QFrame#selfImageEntry[tone="strength"]:hover { background: ${selfImageStrengthHover}; }
    QFrame#selfImageEntry[tone="weakness"]:hover { background: ${selfImageWeaknessHover}; }
    QFrame#selfImageEntry:focus { border-color: ${borderFocus}; }
    QFrame#selfImageDivider { background: ${borderSubtle}; }
)";

const char sectionTabs[] = R"(
    QTabBar::tab {
        background: transparent;
        color: ${textSecondary};
        border: none;
        border-bottom: ${accentBorderWidth}px solid transparent;
        padding: ${spaceMd}px ${spaceMd}px;
        font-size: ${fontTitle}px;
    }
    QTabBar::tab:hover, QTabBar::tab:selected {
        color: ${textPrimary};
    }
    QTabBar::tab:selected {
        border-bottom-color: ${borderFocus};
    }
)";

const char shoppingCatalog[] = R"(
    QTreeWidget#productCategories, QTreeWidget#decisionNavigation {
        background: ${surfaceBase};
        border: none;
        outline: none;
    }
    QTreeWidget#productCategories::item {
        padding: ${spaceTight}px ${spaceXs}px;
    }
    QTreeWidget#decisionNavigation {
        font-size: ${fontTitle}px;
    }
    QTreeWidget#decisionNavigation::item {
        padding: ${spaceSm}px ${spaceMd}px;
    }
    QTreeWidget#productCategories::item:hover, QTreeWidget#decisionNavigation::item:hover { background: ${stateHover}; }
    QTreeWidget#productCategories::item:selected, QTreeWidget#decisionNavigation::item:selected {
        background: ${stateSelected};
    }
    QWidget#catalogProductRow:hover, QWidget#shoppingItemRow:hover { background: ${stateHover}; }
    QWidget#catalogProductRow:focus, QWidget#shoppingItemRow:focus, QWidget#decisionCandidate:focus {
        background: ${stateSelected};
    }
    QWidget#decisionHeader, QWidget#decisionCandidate,
    QWidget#shoppingGroupHeader, QWidget#shoppingFooter { background: ${surfaceRaised}; }
    QWidget#decisionCover { background: ${surfaceInput}; }
    QLabel#productMetadata, QToolButton#catalogOffersToggle, QLabel#shoppingQuantity, QLabel#shoppingCounts {
        color: ${textSecondary};
        font-size: ${fontCaption}px;
    }
    QToolButton#catalogOffersToggle {
        background: transparent;
        border: none;
        padding: 0;
        text-decoration: underline;
    }
    QToolButton#catalogOffersToggle:hover, QToolButton#catalogOffersToggle:focus {
        color: ${textPrimary};
    }
    QLabel#shoppingQuantity {
        background: ${surfaceInput};
        border-radius: ${radiusSm}px;
        padding: ${spaceTight}px ${spaceXs}px;
    }
    QLabel#productName, QLabel#shoppingGroup, QLabel#shoppingTotal {
        font-size: ${fontBody}px;
        font-weight: ${fontWeightEmphasis};
    }
    QLabel#catalogProductName {
        font-size: ${fontTitle}px;
        font-weight: ${fontWeightEmphasis};
    }
    QLabel#decisionTitle, QLabel#decisionBudget {
        font-size: ${fontHeading}px;
        font-weight: ${fontWeightEmphasis};
    }
    QLabel#decisionSecondary {
        color: ${textSecondary};
        font-size: ${fontCaption}px;
    }
    QWidget#shoppingFooter {
        border-top: ${borderWidth}px solid ${borderSubtle};
    }
    QLabel#productPrice, QLabel#catalogOffer { font-size: ${fontBody}px; }
)";

const char splitter[] = "QSplitter::handle { background: ${borderSubtle}; }";

const char nutritionDetail[] = R"(
    QWidget#nutritionDetailContent { background: ${surfaceBase}; }
    QFrame#nutritionHeader { background: ${surfaceRaised}; }
    QFrame#nutritionGroup {
        background: ${surfaceRaised};
        border: ${borderWidth}px solid ${borderSubtle};
        border-radius: ${radiusMd}px;
    }
    QLabel#nutritionTitle {
        color: ${textPrimary};
        font-size: ${fontDetailTitle}px;
        font-weight: ${fontWeightEmphasis};
    }
    QFrame#nutritionSummarySeparator { background: ${borderSubtle}; }
    QLabel#nutritionSummaryCaption {
        color: ${textSecondary};
        font-size: ${fontCaption}px;
    }
    QLabel#nutritionSummaryValue {
        color: ${textPrimary};
        font-size: ${fontDocumentHeading}px;
        font-weight: ${fontWeightEmphasis};
    }
    QLabel#nutritionSectionHeading {
        color: ${textPrimary};
        padding: ${spaceSm}px ${spaceMd}px;
        font-size: ${fontTitle}px;
        font-weight: ${fontWeightEmphasis};
    }
    QPushButton#nutritionGroupHeading {
        color: ${textPrimary};
        background: transparent;
        border: ${borderWidth}px solid transparent;
        padding: ${spaceSm}px ${spaceMd}px;
        font-size: ${fontTitle}px;
        font-weight: ${fontWeightEmphasis};
        text-align: left;
    }
    QPushButton#nutritionGroupHeading:hover { background: ${stateHover}; }
    QPushButton#nutritionGroupHeading:focus { border-color: ${borderFocus}; }
    QFrame#nutritionNutrientRow { border-top: ${borderWidth}px solid ${borderSubtle}; }
)";

const char startLearning[] = R"(
    QPushButton { font-size: ${fontTitle}px; }
    QPushButton:enabled {
        background: ${primaryAction};
        color: ${textOnAction};
        border: ${borderWidth}px solid transparent;
        border-radius: ${radiusMd}px;
    }
    QPushButton:hover:enabled { background: ${primaryActionHover}; }
    QPushButton:pressed:enabled { background: ${primaryActionPressed}; }
    QPushButton:focus:enabled { border-color: ${borderFocus}; }
)";

const char tabCloseButton[] = R"(
    QToolButton {
        background: transparent;
        border: none;
        border-radius: 0;
        padding: ${spaceXs}px;
    }
    QToolButton:hover {
        background: ${stateHover};
    }
    QToolButton:pressed {
        background: ${statePressed};
    }
)";

const char timePicker[] = R"(
    QToolButton, QLineEdit {
        color: ${textPrimary};
        background: ${surfaceRaised};
        border: ${borderWidth}px solid ${borderControl};
        border-radius: 0;
    }
    QToolButton:hover {
        background: ${stateHover};
    }
    QToolButton:checked {
        background: ${stateSelected};
    }
    QToolButton:focus, QLineEdit:focus {
        border-color: ${borderFocus};
    }
    QToolButton#timeHour, QLineEdit, QLabel#timeSeparator {
        font-size: ${fontSection}px;
        font-weight: ${fontWeightEmphasis};
    }
)";

const char toast[] = R"(
    QLabel {
        color: ${textPrimary};
        background: ${surfaceRaised};
        border: ${borderWidth}px solid ${borderSubtle};
        border-radius: ${radiusLg}px;
        padding: ${spaceSm}px ${spaceLg}px;
    }
)";

const char achievementNotification[] = R"(
    QFrame#achievementNotification {
        background: ${surfaceRaised};
        border: ${borderWidth}px solid ${borderSubtle};
        border-radius: ${radiusLg}px;
    }
    QLabel#achievementTitle {
        color: ${textPrimary};
        font-weight: ${fontWeightEmphasis};
    }
    QLabel#achievementDetail {
        color: ${textSecondary};
    }
)";

const char toolButtonWithoutMenuIndicator[] = "QToolButton::menu-indicator { image: none; }";

const char transparentListBackground[] = "QListWidget { background: transparent; }";

const char transparentScrollArea[] = "QScrollArea { background: transparent; }";

const char workspaceTabs[] = R"(
    QTabWidget#workspaceTabs {
        background: ${surfaceRaised};
        border: none;
    }
    QTabWidget#workspaceTabs::pane {
        background: ${surfaceBase};
        border: none;
    }
    QTabBar#workspaceTabBar {
        background: ${surfaceRaised};
        border: none;
        font-family: "${fontFamily}";
        font-size: ${fontTitle}px;
        font-weight: ${fontWeightMedium};
        qproperty-drawBase: 0;
    }
    QTabBar#workspaceTabBar::tab {
        height: ${tabHeight}px;
        margin: 0;
        padding: 0 ${spaceSm}px 0 ${spaceMd}px;
        color: ${textSecondary};
        background: ${surfaceRaised};
        border: none;
        border-bottom: ${accentBorderWidth}px solid transparent;
        border-radius: 0;
    }
    QTabBar#workspaceTabBar::tab:hover {
        color: ${textPrimary};
        background: ${stateHover};
    }
    QTabBar#workspaceTabBar::tab:selected {
        color: ${textPrimary};
        background: ${stateSelected};
    }
    QTabBar#workspaceTabBar > QToolButton {
        color: ${textPrimary};
        background: ${surfaceRaised};
        border: none;
    }
    QTabBar#workspaceTabBar > QToolButton:hover {
        background: ${stateHover};
    }
)";
}
