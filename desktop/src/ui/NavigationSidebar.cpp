#include "NavigationSidebar.h"
#include "resources/Icons.h"
#include "Theme.h"

#include "DomainView.h"
#include "../api/ApiClient.h"

#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QMenu>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

NavigationCard::NavigationCard(
    const QString &title,
    const QIcon &icon,
    const bool collapsible,
    QWidget *parent
) : QFrame(parent), title(title), cardIcon(icon), collapsible(collapsible) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    header = new QWidget(this);
    header->setObjectName("navigationCardHeader");
    header->setFixedHeight(Theme::metric("navigationCardHeight"));
    header->setAttribute(Qt::WA_Hover);
    header->setCursor(Qt::PointingHandCursor);
    header->installEventFilter(this);
    auto *headerLayout = new QHBoxLayout(header);
    const int inset = Theme::metric("spaceLg");
    headerLayout->setContentsMargins(inset, 0, inset, 0);
    headerLayout->setSpacing(Theme::metric("spaceMd"));

    auto *iconLabel = new QLabel(header);
    iconLabel->setObjectName("navigationCardIcon");
    const int iconSize = Theme::metric("iconNavigation");
    iconLabel->setFixedSize(Theme::metric("sidebarIconWidth"), iconSize);
    iconLabel->setAlignment(Qt::AlignCenter);
    iconLabel->setPixmap(cardIcon.pixmap(iconSize, iconSize));
    iconLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    headerLayout->addWidget(iconLabel, 0, Qt::AlignVCenter);

    auto *text = new QWidget(header);
    text->setObjectName("navigationCardText");
    text->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto *textLayout = new QVBoxLayout(text);
    textLayout->setContentsMargins(0, 0, 0, 0);
    textLayout->setSpacing(Theme::metric("spaceTight"));

    auto *titleLabel = new QLabel(title, text);
    titleLabel->setObjectName("navigationCardTitle");
    titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    textLayout->addWidget(titleLabel);

    subtextLabel = new QLabel(text);
    subtextLabel->setObjectName("navigationCardSubtext");
    subtextLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    subtextLabel->hide();
    textLayout->addWidget(subtextLabel);
    headerLayout->addWidget(text, 1, Qt::AlignVCenter);

    if (collapsible) {
        expandButton = new QToolButton(header);
        expandButton->setObjectName("navigationCardExpand");
        expandButton->setArrowType(Qt::DownArrow);
        expandButton->setAutoRaise(true);
        expandButton->setCursor(Qt::PointingHandCursor);
        expandButton->setToolTip("Einklappen");
        headerLayout->addWidget(expandButton);
        connect(expandButton, &QToolButton::clicked, this,
                [this] { setExpanded(!expanded); });
    }
    layout->addWidget(header);

    content = new QWidget(this);
    content->installEventFilter(this);
    moduleContentLayout = new QVBoxLayout(content);
    moduleContentLayout->setContentsMargins(inset, 0, inset, 0);
    layout->addWidget(content);
    content->hide();

    if (!collapsible) {
        setCursor(Qt::PointingHandCursor);
    }
}

QToolButton *NavigationCard::createCompactButton(QWidget *parent) {
    compactButton = new QToolButton(parent);
    compactButton->setObjectName("compactNavigationButton");
    compactButton->setIcon(cardIcon);
    compactButton->setIconSize(Theme::iconSize("iconNavigation"));
    compactButton->setAccessibleName(title);
    compactButton->setToolTip(title);
    compactButton->setCursor(Qt::PointingHandCursor);
    compactButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    compactButton->setFixedHeight(Theme::metric("compactNavigationRowHeight"));
    connect(compactButton, &QToolButton::clicked, this, &NavigationCard::activated);
    return compactButton;
}

void NavigationCard::setActive(const bool active) {
    for (QWidget *widget : {header, static_cast<QWidget *>(compactButton)}) {
        if (widget) {
            widget->setProperty("active", active);
            widget->style()->unpolish(widget);
            widget->style()->polish(widget);
            widget->update();
        }
    }
}

QVBoxLayout *NavigationCard::contentLayout() const {
    content->show();
    return moduleContentLayout;
}

void NavigationCard::setSubtext(const QString &text) {
    subtextLabel->setText(text);
    subtextLabel->show();
}

void NavigationCard::mousePressEvent(QMouseEvent *event) {
    if (!collapsible && event->button() == Qt::LeftButton) {
        event->accept();
        return;
    }
    QFrame::mousePressEvent(event);
}

void NavigationCard::mouseReleaseEvent(QMouseEvent *event) {
    if (!collapsible && event->button() == Qt::LeftButton) {
        emit activated();
        event->accept();
        return;
    }
    QFrame::mouseReleaseEvent(event);
}

void NavigationCard::contextMenuEvent(QContextMenuEvent *event) {
    emit contextMenuRequested(event->globalPos());
    event->accept();
}

bool NavigationCard::eventFilter(QObject *watched, QEvent *event) {
    if (event->type() != QEvent::MouseButtonPress
        && event->type() != QEvent::MouseButtonRelease) {
        return QFrame::eventFilter(watched, event);
    }

    const auto *mouseEvent = static_cast<QMouseEvent *>(event);
    if (mouseEvent->button() != Qt::LeftButton) {
        return QFrame::eventFilter(watched, event);
    }

    if (watched == header) {
        if (event->type() == QEvent::MouseButtonRelease) {
            if (collapsible) {
                setExpanded(!expanded);
            } else {
                emit activated();
            }
        }
        return true;
    }

    if (watched == content && !collapsible) {
        if (event->type() == QEvent::MouseButtonRelease) {
            emit activated();
        }
        return true;
    }

    return QFrame::eventFilter(watched, event);
}

void NavigationCard::setExpanded(const bool open) {
    expanded = open;
    content->setVisible(open);
    expandButton->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    expandButton->setToolTip(open ? "Einklappen" : "Ausklappen");
}

TasksNavigationSection::TasksNavigationSection(
    ApiClient &apiClient,
    QWidget *parent
)
    : NavigationCard("Aufgaben", Icons::get(Icons::Checklist), false, parent) {
    setSubtext("Aufgaben werden geladen …");
    connect(&apiClient, &ApiClient::taskReceived, this,
            [this](const std::vector<Task> &tasks) {
                const int count = static_cast<int>(std::ranges::count_if(
                    tasks, &Task::isOpen
                ));
                if (count == 0) {
                    setSubtext("Keine offenen Aufgaben");
                } else if (count == 1) {
                    setSubtext("1 offene Aufgabe");
                } else {
                    setSubtext(QString::number(count) + " offene Aufgaben");
                }
            });
    connect(&apiClient, &ApiClient::tasksLoadFailed, this,
            [this] { setSubtext("Aufgaben konnten nicht geladen werden"); });
    connect(this, &NavigationCard::activated,
            this, &TasksNavigationSection::openRequested);
    connect(this, &NavigationCard::contextMenuRequested, this,
            [this](const QPoint &position) {
                QMenu menu(this);
                QAction *createAction = menu.addAction(
                    Icons::get(Icons::Add),
                    "Neue Aufgabe erstellen"
                );
                if (menu.exec(position) == createAction) {
                    emit createRequested();
                }
            });
}

CalendarNavigationSection::CalendarNavigationSection(QWidget *parent)
    : NavigationCard("Kalender", Icons::get(Icons::Calendar), false, parent) {
    connect(this, &NavigationCard::activated,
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

IdeasNavigationSection::IdeasNavigationSection(
    ApiClient &apiClient,
    QWidget *parent
) : NavigationCard(
        "Gedanken", Icons::get(Icons::Thoughts), false, parent
    ) {
    setSubtext("Gedanken werden geladen …");
    connect(&apiClient, &ApiClient::ideasReceived, this,
            [this](const std::vector<Idea> &ideas) {
                const int count = static_cast<int>(std::count_if(
                    ideas.begin(), ideas.end(),
                    [](const Idea &idea) { return idea.stateId == 1; }
                ));
                setSubtext(QString::number(count) + " aktive Gedanken");
            });
    connect(this, &NavigationCard::activated,
            this, &IdeasNavigationSection::openRequested);
    connect(this, &NavigationCard::contextMenuRequested, this,
            [this](const QPoint &position) {
                QMenu menu(this);
                QAction *createAction = menu.addAction(
                    Icons::get(Icons::Add),
                    "Neuen Gedanken erstellen"
                );
                if (menu.exec(position) == createAction) {
                    emit createRequested();
                }
            });
}

LearningNavigationSection::LearningNavigationSection(
    ApiClient &apiClient,
    QWidget *parent
)
    : NavigationCard(
        "Lernkarten", Icons::get(Icons::Layers), false, parent
    ) {
    setSubtext("Lernkarten werden geladen …");
    connect(&apiClient, &ApiClient::dueFlashcardCountReceived, this,
            [this](const int count) {
                if (count == 0) {
                    setSubtext("Keine fälligen Lernkarten");
                } else if (count == 1) {
                    setSubtext("1 fällige Lernkarte");
                } else {
                    setSubtext(QString::number(count) + " fällige Lernkarten");
                }
            });
    connect(&apiClient, &ApiClient::dueFlashcardsLoadFailed, this,
            [this] { setSubtext("Lernkarten konnten nicht geladen werden"); });
    connect(this, &NavigationCard::activated,
            this, &LearningNavigationSection::openRequested);
    connect(this, &NavigationCard::contextMenuRequested, this,
            [this](const QPoint &position) {
                QMenu menu(this);
                QAction *createSetAction = menu.addAction("Lernsatz erstellen");
                QAction *refreshAction = menu.addAction("Aktualisieren");
                QAction *selected = menu.exec(position);
                if (selected == createSetAction) {
                    emit createSetRequested();
                } else if (selected == refreshAction) {
                    emit refreshRequested();
                }
            });
}

RssNavigationSection::RssNavigationSection(ApiClient &apiClient, QWidget *parent)
    : NavigationCard("RSS", Icons::get(Icons::Rss), false, parent) {
    setSubtext("Beiträge werden geladen …");
    connect(&apiClient, &ApiClient::rssEntriesReceived, this,
            [this](const std::vector<RssEntry> &entries) {
                const int unread = static_cast<int>(std::count_if(
                    entries.begin(), entries.end(),
                    [](const RssEntry &entry) { return !entry.isRead; }
                ));
                setSubtext(
                    unread == 1
                        ? "1 ungelesener Beitrag"
                        : QString::number(unread) + " ungelesene Beiträge"
                );
            });
    connect(this, &NavigationCard::activated,
            this, &RssNavigationSection::openRequested);
    connect(this, &NavigationCard::contextMenuRequested, this,
            [this](const QPoint &position) {
                QMenu menu(this);
                QAction *createFeedAction = menu.addAction("Feed abonnieren");
                QAction *refreshAction = menu.addAction("Alle Feeds aktualisieren");
                QAction *selected = menu.exec(position);
                if (selected == createFeedAction) {
                    emit createFeedRequested();
                } else if (selected == refreshAction) {
                    emit refreshAllRequested();
                }
            });
}

MediaNavigationSection::MediaNavigationSection(QWidget *parent)
    : NavigationCard("Filme und Serien",
                     Icons::get(Icons::Media), false, parent) {
    connect(this, &NavigationCard::activated, this, &MediaNavigationSection::openRequested);
    connect(this, &NavigationCard::contextMenuRequested, this, [this](const QPoint &position) {
        QMenu menu(this);
        QAction *importAction = menu.addAction("Film oder Serie importieren");
        if (menu.exec(position) == importAction) {
            emit importRequested();
        }
    });
}

ActualizationNavigationSection::ActualizationNavigationSection(
    ApiClient &apiClient,
    QWidget *parent
) : NavigationCard(
        "Aufschriebe", Icons::get(Icons::QuillPen), true, parent
    ) {
    domainNavigation = new DomainView(apiClient, this);
    domainNavigation->setNodeOpenHandler(
        [this](const int nodeId, const QString &title) {
            emit openDomainNodeRequested(nodeId, title, domainNavigation);
        }
    );
    contentLayout()->addWidget(domainNavigation);
}

void ActualizationNavigationSection::setBeforeNodeActionHandler(
    BeforeNodeActionHandler handler
) {
    domainNavigation->setBeforeNodeActionHandler(std::move(handler));
}

NavigationSidebar::NavigationSidebar(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent) {
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(Theme::style(Theme::mainNavigation));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 1, 0);
    layout->setSpacing(0);

    navigationPages = new QStackedWidget(this);
    layout->addWidget(navigationPages);

    auto *scrollArea = new QScrollArea(navigationPages);
    scrollArea->setObjectName("navigationScrollArea");
    auto *compactScrollArea = new QScrollArea(navigationPages);
    compactScrollArea->setObjectName("compactNavigationScrollArea");
    for (auto *area : {scrollArea, compactScrollArea}) {
        area->setWidgetResizable(true);
        area->setFrameShape(QFrame::NoFrame);
        area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        navigationPages->addWidget(area);
    }

    auto *cardContainer = new QWidget(scrollArea);
    cardContainer->setObjectName("navigationCardContainer");
    auto *cardLayout = new QVBoxLayout(cardContainer);
    cardLayout->setContentsMargins(0, Theme::metric("spaceSm"), 0, Theme::metric("spaceLg"));
    cardLayout->setSpacing(0);

    auto *compactContainer = new QWidget(compactScrollArea);
    compactContainer->setObjectName("compactNavigationContainer");
    auto *compactLayout = new QVBoxLayout(compactContainer);
    compactLayout->setContentsMargins(0, Theme::metric("spaceSm"), 0, Theme::metric("spaceLg"));
    compactLayout->setSpacing(0);

    auto *tasksSection = new TasksNavigationSection(apiClient, cardContainer);
    auto *contextsSection = new NavigationCard(
        "Kontexte", Icons::get(Icons::Category), false, cardContainer
    );
    auto *calendarSection = new CalendarNavigationSection(cardContainer);
    auto *journalSection = new NavigationCard("Tagebuch", Icons::get(Icons::Journal), false, cardContainer);
    auto *routinesSection = new NavigationCard("Routinen", Icons::get(Icons::Routine), false, cardContainer);
    auto *ideasSection = new IdeasNavigationSection(apiClient, cardContainer);
    auto *personsSection = new NavigationCard("Personen", Icons::get(Icons::Persons), false, cardContainer);
    auto *learningSection = new LearningNavigationSection(apiClient, cardContainer);
    auto *rssSection = new RssNavigationSection(apiClient, cardContainer);
    auto *sourcesSection = new NavigationCard(
        "Quellen", Icons::get(Icons::Bookmark), false, cardContainer
    );
    auto *textCollectionSection = new NavigationCard(
        "Textsammlung", Icons::get(Icons::Quotes), false, cardContainer
    );
    auto *booksSection = new NavigationCard("Bücher", Icons::get(Icons::Book), false, cardContainer);
    auto *mediaSection = new MediaNavigationSection(cardContainer);
    auto *musicSection = new NavigationCard("Musik", Icons::get(Icons::Music), false, cardContainer);
    auto *filesSection = new NavigationCard("Dateien", Icons::get(Icons::Folder), false, cardContainer);
    actualizationSection = new ActualizationNavigationSection(
        apiClient, cardContainer
    );
    const std::pair<QString, NavigationCard *> mainSections[] = {
        {"tasks", tasksSection}, {"contexts", contextsSection},
        {"calendar", calendarSection}, {"journal", journalSection},
        {"routines", routinesSection}, {"ideas", ideasSection},
        {"persons", personsSection},
        {"learning", learningSection}, {"rss", rssSection},
        {"sources", sourcesSection}, {"text-entries", textCollectionSection},
        {"books", booksSection}, {"media", mediaSection},
        {"music", musicSection}, {"files", filesSection}
    };

    const auto showPersonMenu = [this](const QPoint &position) {
        QMenu menu(this);
        const auto *create = menu.addAction(Icons::get(Icons::Add), "Neue Person erstellen");
        if (menu.exec(position) == create) {
            emit createPersonRequested();
        }
    };
    const auto showMusicMenu = [this](const QPoint &position) {
        QMenu menu(this);
        const auto *import = menu.addAction(Icons::get(Icons::Add), "Titel importieren …");
        const auto *createGenre = menu.addAction(Icons::get(Icons::Add), "Genre hinzufügen …");
        const auto *selected = menu.exec(position);
        if (selected == import) {
            emit importMusicRequested();
        } else if (selected == createGenre) {
            emit createMusicGenreRequested();
        }
    };
    for (const auto &[key, section] : mainSections) {
        sections.insert(key, section);
        cardLayout->addWidget(section);
        auto *button = section->createCompactButton(compactContainer);
        compactLayout->addWidget(button);
        if (section == personsSection) {
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(button, &QToolButton::customContextMenuRequested, this,
                    [button, showPersonMenu](const QPoint &position) {
                        showPersonMenu(button->mapToGlobal(position));
                    });
        }
        if (section == musicSection) {
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(button, &QToolButton::customContextMenuRequested, this,
                    [button, showMusicMenu](const QPoint &position) {
                        showMusicMenu(button->mapToGlobal(position));
                    });
        }
    }
    auto *divider = new QFrame(cardContainer);
    divider->setObjectName("navigationSectionDivider");
    divider->setFixedHeight(1);
    cardLayout->addSpacing(Theme::metric("spaceSm"));
    cardLayout->addWidget(divider);
    cardLayout->addWidget(actualizationSection);
    cardLayout->addStretch();
    scrollArea->setWidget(cardContainer);
    compactLayout->addStretch();
    compactScrollArea->setWidget(compactContainer);
    setExpanded(true);

    connect(tasksSection, &TasksNavigationSection::openRequested,
            this, &NavigationSidebar::openTasksRequested);
    connect(personsSection, &NavigationCard::activated, this, &NavigationSidebar::openPersonsRequested);
    connect(personsSection, &NavigationCard::contextMenuRequested, this, showPersonMenu);
    connect(contextsSection, &NavigationCard::activated,
            this, &NavigationSidebar::openContextsRequested);
    connect(contextsSection, &NavigationCard::contextMenuRequested, this,
            [this](const QPoint &position) {
                QMenu menu(this);
                const auto *create = menu.addAction(
                    Icons::get(Icons::Add), "Kontext erstellen"
                );
                if (menu.exec(position) == create) {
                    emit createContextRequested();
                }
            });
    connect(calendarSection, &CalendarNavigationSection::openRequested,
            this, &NavigationSidebar::openCalendarRequested);
    connect(journalSection, &NavigationCard::activated, this, &NavigationSidebar::openJournalRequested);
    connect(routinesSection, &NavigationCard::activated, this, &NavigationSidebar::openRoutinesRequested);
    auto *routineMenu = new QMenu(routinesSection);
    routineMenu->addAction(Icons::get(Icons::Add), "Standardroutine erstellen", this, [this] {
        emit createRoutineRequested(std::nullopt);
    });
    auto *systemRoutineMenu = routineMenu->addMenu("Systemroutine erstellen");
    systemRoutineMenu->addAction("Systemroutinen werden geladen …")->setEnabled(false);
    connect(routinesSection, &NavigationCard::contextMenuRequested, this,
            [&apiClient, routineMenu](const QPoint &position) {
                apiClient.getSystemRoutineTypes();
                routineMenu->popup(position);
            });
    connect(&apiClient, &ApiClient::systemRoutineTypesReceived, this,
            [this, systemRoutineMenu](const std::vector<SystemRoutineType> &types) {
                systemRoutineMenu->clear();
                for (const auto &type : types) {
                    const QString label = type.isCreated ? type.name + " · Bereits eingerichtet" : type.name;
                    auto *action = systemRoutineMenu->addAction(label, this, [this, type] {
                        emit createRoutineRequested(type);
                    });
                    action->setEnabled(!type.isCreated);
                }
                if (systemRoutineMenu->isEmpty()) {
                    systemRoutineMenu->addAction("Keine Systemroutine verfügbar")->setEnabled(false);
                }
            });
    connect(ideasSection, &IdeasNavigationSection::openRequested,
            this, &NavigationSidebar::openIdeasRequested);
    connect(learningSection, &LearningNavigationSection::openRequested,
            this, &NavigationSidebar::openLearningRequested);
    connect(learningSection, &LearningNavigationSection::createSetRequested,
            this, &NavigationSidebar::createLearningSetRequested);
    connect(rssSection, &RssNavigationSection::openRequested,
            this, &NavigationSidebar::openRssRequested);
    connect(sourcesSection, &NavigationCard::activated,
            this, &NavigationSidebar::openSourcesRequested);
    connect(sourcesSection, &NavigationCard::contextMenuRequested, this,
            [this](const QPoint &position) {
                QMenu menu(this);
                const auto *addUrl = menu.addAction("URL-Quelle");
                const auto *addDocument = menu.addAction("Dokumentquelle");
                const auto *selected = menu.exec(position);
                if (selected == addUrl) {
                    emit createUrlSourceRequested();
                } else if (selected == addDocument) {
                    emit createDocumentSourceRequested();
                }
            });
    connect(textCollectionSection, &NavigationCard::activated,
            this, &NavigationSidebar::openTextEntriesRequested);
    connect(booksSection, &NavigationCard::activated,
            this, &NavigationSidebar::openBooksRequested);
    auto *importBook = new QAction("EPUB importieren", booksSection);
    connect(importBook, &QAction::triggered, this, [this, importBook] {
        emit importBookRequested(*importBook);
    });
    connect(booksSection, &NavigationCard::contextMenuRequested, this,
            [this, importBook](const QPoint &position) {
                QMenu menu(this);
                menu.addAction(importBook);
                menu.exec(position);
            });
    connect(textCollectionSection, &NavigationCard::contextMenuRequested, this,
            [this](const QPoint &position) {
                QMenu menu(this);
                menu.addAction("Texteintrag erstellen", this, &NavigationSidebar::createTextEntryRequested);
                menu.addSeparator();
                menu.addAction("Kategorien verwalten", this, &NavigationSidebar::manageTextCategoriesRequested);
                menu.exec(position);
            });
    connect(mediaSection, &MediaNavigationSection::openRequested,
            this, &NavigationSidebar::openMediaRequested);
    connect(filesSection, &NavigationCard::activated,
            this, &NavigationSidebar::openFilesRequested);
    connect(mediaSection, &MediaNavigationSection::importRequested,
            this, &NavigationSidebar::importMediaRequested);
    connect(musicSection, &NavigationCard::activated, this, &NavigationSidebar::openMusicRequested);
    connect(musicSection, &NavigationCard::contextMenuRequested, this, showMusicMenu);
    connect(rssSection, &RssNavigationSection::createFeedRequested,
            this, &NavigationSidebar::createRssFeedRequested);
    connect(rssSection, &RssNavigationSection::refreshAllRequested,
            this, &NavigationSidebar::refreshAllRssRequested);
    connect(tasksSection, &TasksNavigationSection::createRequested,
            this, &NavigationSidebar::createTaskRequested);
    connect(calendarSection, &CalendarNavigationSection::createRequested,
            this, &NavigationSidebar::createCalendarEntryRequested);
    connect(calendarSection, &CalendarNavigationSection::refreshRequested,
            this, &NavigationSidebar::refreshCalendarRequested);
    connect(ideasSection, &IdeasNavigationSection::createRequested,
            this, &NavigationSidebar::createIdeaRequested);
    connect(learningSection, &LearningNavigationSection::refreshRequested,
            this, &NavigationSidebar::refreshLearningRequested);
    connect(actualizationSection,
            &ActualizationNavigationSection::openDomainNodeRequested,
            this, &NavigationSidebar::openDomainNodeRequested);
}

void NavigationSidebar::setExpanded(const bool expanded) {
    navigationPages->setCurrentIndex(expanded ? 0 : 1);
    setFixedWidth(expanded ? 400 : Theme::metric("compactNavigationWidth"));
}

void NavigationSidebar::setActiveView(const QString &key) {
    NavigationCard *section = key.startsWith("domain_node:")
        ? actualizationSection : sections.value(key.startsWith("books:") ? "books" : key);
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

void NavigationSidebar::setBeforeNodeActionHandler(
    BeforeNodeActionHandler handler
) {
    actualizationSection->setBeforeNodeActionHandler(std::move(handler));
}
