#include "NavigationSidebar.h"
#include "SoundFeedback.h"
#include "resources/Icons.h"
#include "Theme.h"

#include "../api/ApiClient.h"

#include <QAction>
#include <QContextMenuEvent>
#include <QFontMetrics>
#include <QFrame>
#include <QMenu>
#include <QPainter>
#include <QScrollArea>
#include <QStyle>
#include <QStyleOption>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

NavigationCard::NavigationCard(
    const QString &title,
    const QIcon &icon,
    QWidget *parent
) : QAbstractButton(parent) {
    setObjectName("navigationCard");
    setText(title);
    setIcon(icon);
    setIconSize(Theme::iconSize("iconNavigation"));
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(Theme::metric("navigationCardHeight"));
    setCursor(Qt::PointingHandCursor);
}

void NavigationCard::setExpanded(const bool expanded) {
    this->expanded = expanded;
    setToolTip(expanded ? QString{} : text());
    update();
}

void NavigationCard::setActive(const bool active) {
    setProperty("active", active);
    style()->unpolish(this);
    style()->polish(this);
    update();
}

void NavigationCard::setCount(const int count, const QString &description) {
    countText = count > 0 ? QString::number(count) : QString{};
    setAccessibleDescription(countText.isEmpty() ? QString{} : description.arg(countText));
    update();
}

void NavigationCard::paintEvent(QPaintEvent *) {
    QStyleOption option;
    option.initFrom(this);
    QPainter painter(this);
    style()->drawPrimitive(QStyle::PE_Widget, &option, &painter, this);

    const int compactWidth = expanded ? Theme::metric("compactNavigationWidth") : width();
    const QSize size = iconSize();
    const QRect iconRect((compactWidth - size.width()) / 2, (height() - size.height()) / 2,
                         size.width(), size.height());
    icon().paint(&painter, iconRect);

    const int gap = Theme::metric("spaceMd");
    const int inset = (compactWidth - Theme::metric("sidebarIconWidth")) / 2;
    QRect titleRect = rect().adjusted(compactWidth - inset + gap, 0, -inset, 0);
    if (!countText.isEmpty()) {
        QFont badgeFont = font();
        badgeFont.setPixelSize(Theme::metric("fontCaption"));
        badgeFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        const QFontMetricsF metrics(badgeFont);
        const qreal badgeHeight = metrics.height() + 2 * Theme::metric("spaceTight");
        const int padding = Theme::metric("spaceXs");
        const qreal right = expanded ? titleRect.right() + 1 : width() - padding;
        const qreal maxWidth = expanded ? titleRect.width() : right - padding;
        const qreal textWidth = metrics.horizontalAdvance(countText);
        const qreal badgeWidth = qMin(maxWidth, qMax(badgeHeight, textWidth + 2 * padding));
        const qreal top = expanded ? (height() - badgeHeight) / 2
                                   : iconRect.top() - badgeHeight / 2 + padding;
        const QRectF badge(right - badgeWidth, top, badgeWidth, badgeHeight);
        titleRect.setRight(badge.toAlignedRect().left() - gap - 1);

        painter.save();
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Theme::color("sidebarCountBackground"));
        painter.drawRoundedRect(badge, badgeHeight / 2, badgeHeight / 2);
        painter.setFont(badgeFont);
        painter.setPen(Theme::color("sidebarHighlightText"));
        const qreal scale = qMin(1.0, (badgeWidth - 2 * padding) / textWidth);
        painter.translate(badge.center().x(), 0);
        painter.scale(scale, 1);
        painter.drawText(QRectF(-badgeWidth / (2 * scale), top, badgeWidth / scale, badgeHeight),
                         Qt::AlignCenter | Qt::TextSingleLine, countText);
        painter.restore();
    }

    if (expanded) {
        painter.setFont(font());
        painter.setPen(Theme::color("textPrimary"));
        painter.drawText(titleRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                         fontMetrics().elidedText(text(), Qt::ElideRight, titleRect.width()));
    }
}

void NavigationCard::contextMenuEvent(QContextMenuEvent *event) {
    emit contextMenuRequested(event->reason() == QContextMenuEvent::Keyboard
        ? mapToGlobal(rect().center()) : event->globalPos());
    event->accept();
}

ContextsNavigationSection::ContextsNavigationSection(
    ApiClient &apiClient,
    QWidget *parent
)
    : NavigationCard("Kontexte", Icons::get(Icons::Category), parent) {
    connect(&apiClient, &ApiClient::taskReceived, this,
            [this](const std::vector<Task> &tasks) {
                const auto now = QDateTime::currentDateTimeUtc();
                const int count = static_cast<int>(std::ranges::count_if(
                    tasks, [now](const Task &task) {
                        return task.isOpen() && (!task.routine || task.routine->isCurrent(now));
                    }
                ));
                setCount(count, "Offene Aufgaben: %1");
            });
    connect(&apiClient, &ApiClient::tasksLoadFailed, this,
            [this] { setCount(0); });
}

CalendarNavigationSection::CalendarNavigationSection(QWidget *parent)
    : NavigationCard("Kalender", Icons::get(Icons::Calendar), parent) {
    connect(this, &NavigationCard::clicked,
            this, &CalendarNavigationSection::openRequested);
    connect(this, &NavigationCard::contextMenuRequested, this,
            [this](const QPoint &position) {
                QMenu menu(this);
                QAction *createAction = menu.addAction(
                    Icons::get(Icons::Add),
                    "Neuen Eintrag erstellen"
                );
                QAction *refreshAction = menu.addAction("Aktualisieren");
                QAction *selectedAction = menu.exec(position);
                if (selectedAction == createAction) {
                    emit createRequested();
                } else if (selectedAction == refreshAction) {
                    emit refreshRequested();
                }
            });
}

LearningNavigationSection::LearningNavigationSection(
    ApiClient &apiClient,
    QWidget *parent
)
    : NavigationCard(
        "Lernkarten", Icons::get(Icons::Layers), parent
    ) {
    connect(&apiClient, &ApiClient::dueFlashcardCountReceived, this,
            [this](const int count) {
                setCount(count, "Fällige Lernkarten: %1");
            });
    connect(&apiClient, &ApiClient::dueFlashcardsLoadFailed, this,
            [this] { setCount(0); });
    connect(this, &NavigationCard::clicked,
            this, &LearningNavigationSection::openRequested);
}

RssNavigationSection::RssNavigationSection(ApiClient &apiClient, QWidget *parent)
    : NavigationCard("RSS", Icons::get(Icons::Rss), parent) {
    connect(&apiClient, &ApiClient::rssEntriesReceived, this,
            [this](const std::vector<RssEntry> &entries) {
                const int unread = static_cast<int>(std::count_if(
                    entries.begin(), entries.end(),
                    [](const RssEntry &entry) { return !entry.isRead; }
                ));
                setCount(unread, "Ungelesene Beiträge: %1");
            });
    connect(this, &NavigationCard::clicked,
            this, &RssNavigationSection::openRequested);
}

NavigationSidebar::NavigationSidebar(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent) {
    setAttribute(Qt::WA_StyledBackground);
    setPalette(Theme::surfacePalette("surfaceChrome"));
    setStyleSheet(Theme::style(Theme::mainNavigation));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 1, 0);
    layout->setSpacing(0);

    auto *scrollArea = new QScrollArea(this);
    scrollArea->setObjectName("navigationScrollArea");
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(scrollArea);

    auto *cardContainer = new QWidget(scrollArea);
    cardContainer->setObjectName("navigationCardContainer");
    auto *cardLayout = new QVBoxLayout(cardContainer);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    cardLayout->setSpacing(0);

    auto *contextsSection = new ContextsNavigationSection(apiClient, cardContainer);
    auto *calendarSection = new CalendarNavigationSection(cardContainer);
    auto *shoppingSection = new NavigationCard("Einkauf", Icons::get(Icons::ShoppingCart), cardContainer);
    auto *rssSection = new RssNavigationSection(apiClient, cardContainer);
    auto *personsSection = new NavigationCard("Personen", Icons::get(Icons::Persons), cardContainer);

    auto *languagesSection = new NavigationCard("Sprachen", Icons::get(Icons::Language), cardContainer);
    auto *journalSection = new NavigationCard("Tagebuch", Icons::get(Icons::Journal), cardContainer);
    auto *booksSection = new NavigationCard("Bücher", Icons::get(Icons::Book), cardContainer);
    auto *textCollectionSection = new NavigationCard(
        "Textsammlungen", Icons::get(Icons::Quotes), cardContainer
    );

    auto *domainNotesSection = new NavigationCard(
        "Aufschriebe", Icons::get(Icons::QuillPen), cardContainer
    );
    auto *learningSection = new LearningNavigationSection(apiClient, cardContainer);
    auto *sourcesSection = new NavigationCard(
        "Quellen", Icons::get(Icons::Bookmark), cardContainer
    );

    auto *mediaSection = new NavigationCard("Filmwerke", Icons::get(Icons::Media), cardContainer);
    auto *musicSection = new NavigationCard("Musik", Icons::get(Icons::Music), cardContainer);
    auto *gallerySection = new NavigationCard("Galerie", Icons::get(Icons::Gallery), cardContainer);
    auto *danceSection = new NavigationCard("Tanz", Icons::get(Icons::Dance), cardContainer);
    auto *fitnessSection = new NavigationCard("Fitness", Icons::get(Icons::Fitness), cardContainer);
    auto *nutritionSection = new NavigationCard("Ernährung", Icons::get(Icons::Sprout), cardContainer);
    const struct {
        QString key;
        NavigationCard *section;
        bool startsNewGroup = false;
    } mainSections[] = {
        {"contexts", contextsSection},
        {"calendar", calendarSection},
        {"shopping", shoppingSection},
        {"rss", rssSection},
        {"persons", personsSection},

        {"languages", languagesSection, true},
        {"journal", journalSection},
        {"books", booksSection},
        {"text-entries", textCollectionSection},

        {"domain-notes", domainNotesSection, true},
        {"learning", learningSection},
        {"sources", sourcesSection},

        {"media", mediaSection, true},
        {"music", musicSection},
        {"gallery", gallerySection},
        {"dance", danceSection},
        {"fitness", fitnessSection},
        {"nutrition", nutritionSection}
    };

    for (const auto &[key, section, startsNewGroup] : mainSections) {
        if (startsNewGroup) {
            auto *separator = new QFrame(cardContainer);
            separator->setObjectName("navigationGroupSeparator");
            separator->setFixedHeight(1);
            cardLayout->addWidget(separator);
        }
        sections.insert(key, section);
        cardLayout->addWidget(section);
        connect(section, &NavigationCard::clicked, this, [] {
            SoundFeedback::instance().play(SoundFeedback::Cue::Navigation);
        });
    }
    cardLayout->addStretch();
    scrollArea->setWidget(cardContainer);
    setExpanded(false);

    connect(personsSection, &NavigationCard::clicked, this, &NavigationSidebar::openPersonsRequested);
    connect(shoppingSection, &NavigationCard::clicked, this, &NavigationSidebar::openShoppingRequested);
    connect(contextsSection, &NavigationCard::clicked,
            this, &NavigationSidebar::openContextsRequested);
    connect(calendarSection, &CalendarNavigationSection::openRequested,
            this, &NavigationSidebar::openCalendarRequested);
    connect(journalSection, &NavigationCard::clicked, this, &NavigationSidebar::openJournalRequested);
    connect(languagesSection, &NavigationCard::clicked, this, &NavigationSidebar::openLanguagesRequested);
    connect(learningSection, &LearningNavigationSection::openRequested,
            this, &NavigationSidebar::openLearningRequested);
    connect(rssSection, &RssNavigationSection::openRequested,
            this, &NavigationSidebar::openRssRequested);
    connect(sourcesSection, &NavigationCard::clicked,
            this, &NavigationSidebar::openSourcesRequested);
    connect(textCollectionSection, &NavigationCard::clicked,
            this, &NavigationSidebar::openTextEntriesRequested);
    connect(booksSection, &NavigationCard::clicked,
            this, &NavigationSidebar::openBooksRequested);
    connect(mediaSection, &NavigationCard::clicked, this, &NavigationSidebar::openMediaRequested);
    connect(gallerySection, &NavigationCard::clicked, this, &NavigationSidebar::openGalleryRequested);
    connect(danceSection, &NavigationCard::clicked, this, &NavigationSidebar::openDanceRequested);
    connect(fitnessSection, &NavigationCard::clicked, this, &NavigationSidebar::openFitnessRequested);
    connect(nutritionSection, &NavigationCard::clicked, this, &NavigationSidebar::openNutritionRequested);
    connect(musicSection, &NavigationCard::clicked, this, &NavigationSidebar::openMusicRequested);
    connect(calendarSection, &CalendarNavigationSection::createRequested,
            this, &NavigationSidebar::createCalendarEntryRequested);
    connect(calendarSection, &CalendarNavigationSection::refreshRequested,
            this, &NavigationSidebar::refreshCalendarRequested);
    connect(domainNotesSection, &NavigationCard::clicked,
            this, &NavigationSidebar::openDomainNotesRequested);
}

void NavigationSidebar::setExpanded(const bool expanded) {
    for (auto *section : std::as_const(sections)) {
        section->setExpanded(expanded);
    }
}

void NavigationSidebar::setActiveView(const QString &key) {
    QString sectionKey = key;
    if (key.startsWith("domain_node:")) {
        sectionKey = "domain-notes";
    } else if (key.startsWith("books:")) {
        sectionKey = "books";
    }
    NavigationCard *section = sections.value(sectionKey);
    if (section == activeSection) {
        return;
    }
    if (activeSection) {
        activeSection->setActive(false);
    }
    activeSection = section;
    if (activeSection) {
        activeSection->setActive(true);
    }
}
