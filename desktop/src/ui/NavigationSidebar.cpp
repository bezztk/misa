#include "NavigationSidebar.h"
#include "resources/Icons.h"
#include "Theme.h"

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
    QWidget *parent
) : QFrame(parent), title(title), cardIcon(icon) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    setCursor(Qt::PointingHandCursor);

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

    layout->addWidget(header);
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

void NavigationCard::setSubtext(const QString &text) {
    subtextLabel->setText(text);
    subtextLabel->setVisible(!text.isEmpty());
}

void NavigationCard::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        event->accept();
        return;
    }
    QFrame::mousePressEvent(event);
}

void NavigationCard::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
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
    if (watched != header || (event->type() != QEvent::MouseButtonPress
        && event->type() != QEvent::MouseButtonRelease)) {
        return QFrame::eventFilter(watched, event);
    }

    const auto *mouseEvent = static_cast<QMouseEvent *>(event);
    if (mouseEvent->button() != Qt::LeftButton) {
        return QFrame::eventFilter(watched, event);
    }

    if (event->type() == QEvent::MouseButtonRelease) {
        emit activated();
    }
    return true;
}

TasksNavigationSection::TasksNavigationSection(
    ApiClient &apiClient,
    QWidget *parent
)
    : NavigationCard("Aufgaben", Icons::get(Icons::Checklist), parent) {
    connect(&apiClient, &ApiClient::taskReceived, this,
            [this](const std::vector<Task> &tasks) {
                const auto now = QDateTime::currentDateTimeUtc();
                const int count = static_cast<int>(std::ranges::count_if(
                    tasks, [now](const Task &task) {
                        return task.isOpen() && (!task.routine || task.routine->isCurrent(now));
                    }
                ));
                if (count == 0) {
                    setSubtext({});
                } else if (count == 1) {
                    setSubtext("1 offene Aufgabe");
                } else {
                    setSubtext(QString::number(count) + " offene Aufgaben");
                }
            });
    connect(&apiClient, &ApiClient::tasksLoadFailed, this,
            [this] { setSubtext({}); });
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
    : NavigationCard("Kalender", Icons::get(Icons::Calendar), parent) {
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
        "Gedanken", Icons::get(Icons::Thoughts), parent
    ) {
    connect(&apiClient, &ApiClient::ideasReceived, this,
            [this](const std::vector<Idea> &ideas) {
                const int count = static_cast<int>(std::count_if(
                    ideas.begin(), ideas.end(),
                    [](const Idea &idea) { return idea.stateId == 1; }
                ));
                setSubtext(count > 0 ? QString::number(count) + " aktive Gedanken" : QString{});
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
        "Lernkarten", Icons::get(Icons::Layers), parent
    ) {
    connect(&apiClient, &ApiClient::dueFlashcardCountReceived, this,
            [this](const int count) {
                if (count <= 0) {
                    setSubtext({});
                } else if (count == 1) {
                    setSubtext("1 fällige Lernkarte");
                } else {
                    setSubtext(QString::number(count) + " fällige Lernkarten");
                }
            });
    connect(&apiClient, &ApiClient::dueFlashcardsLoadFailed, this,
            [this] { setSubtext({}); });
    connect(this, &NavigationCard::activated,
            this, &LearningNavigationSection::openRequested);
    connect(this, &NavigationCard::contextMenuRequested, this,
            [this](const QPoint &position) {
                QMenu menu(this);
                QAction *createFlashcardAction = menu.addAction("Lernkarte erstellen");
                QAction *createSetAction = menu.addAction("Lernsatz erstellen");
                QAction *refreshAction = menu.addAction("Aktualisieren");
                QAction *selected = menu.exec(position);
                if (selected == createFlashcardAction) {
                    emit createFlashcardRequested();
                } else if (selected == createSetAction) {
                    emit createSetRequested();
                } else if (selected == refreshAction) {
                    emit refreshRequested();
                }
            });
}

RssNavigationSection::RssNavigationSection(ApiClient &apiClient, QWidget *parent)
    : NavigationCard("RSS", Icons::get(Icons::Rss), parent) {
    connect(&apiClient, &ApiClient::rssEntriesReceived, this,
            [this](const std::vector<RssEntry> &entries) {
                const int unread = static_cast<int>(std::count_if(
                    entries.begin(), entries.end(),
                    [](const RssEntry &entry) { return !entry.isRead; }
                ));
                if (unread == 0) {
                    setSubtext({});
                } else if (unread == 1) {
                    setSubtext("1 ungelesener Beitrag");
                } else {
                    setSubtext(QString::number(unread) + " ungelesene Beiträge");
                }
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
    : NavigationCard("Filmwerke",
                     Icons::get(Icons::Media), parent) {
    connect(this, &NavigationCard::activated, this, &MediaNavigationSection::openRequested);
    connect(this, &NavigationCard::contextMenuRequested, this, [this](const QPoint &position) {
        QMenu menu(this);
        QAction *importAction = menu.addAction("Film oder Serie importieren");
        if (menu.exec(position) == importAction) {
            emit importRequested();
        }
    });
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
        area->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        navigationPages->addWidget(area);
    }

    auto *cardContainer = new QWidget(scrollArea);
    cardContainer->setObjectName("navigationCardContainer");
    auto *cardLayout = new QVBoxLayout(cardContainer);
    cardLayout->setContentsMargins(0, 0, 0, Theme::metric("spaceLg"));
    cardLayout->setSpacing(0);

    auto *compactContainer = new QWidget(compactScrollArea);
    compactContainer->setObjectName("compactNavigationContainer");
    auto *compactLayout = new QVBoxLayout(compactContainer);
    compactLayout->setContentsMargins(0, 0, 0, Theme::metric("spaceLg"));
    compactLayout->setSpacing(0);

    auto *tasksSection = new TasksNavigationSection(apiClient, cardContainer);
    auto *domainNotesSection = new NavigationCard(
        "Aufschriebe", Icons::get(Icons::QuillPen), cardContainer
    );
    auto *contextsSection = new NavigationCard(
        "Kontexte", Icons::get(Icons::Category), cardContainer
    );
    auto *calendarSection = new CalendarNavigationSection(cardContainer);
    auto *journalSection = new NavigationCard("Tagebuch", Icons::get(Icons::Journal), cardContainer);
    auto *decisionJournalSection = new NavigationCard("Entscheidungen", Icons::get(Icons::Checklist), cardContainer);
    auto *experimentsSection = new NavigationCard("Experimente", Icons::get(Icons::Blueprint), cardContainer);
    auto *selfImageSection = new NavigationCard("Selbstbild", Icons::get(Icons::Person), cardContainer);
    auto *languagesSection = new NavigationCard("Sprachen", Icons::get(Icons::Language), cardContainer);
    auto *ideasSection = new IdeasNavigationSection(apiClient, cardContainer);
    auto *personsSection = new NavigationCard("Personen", Icons::get(Icons::Persons), cardContainer);
    auto *shoppingSection = new NavigationCard("Einkauf", Icons::get(Icons::ShoppingCart), cardContainer);
    auto *learningSection = new LearningNavigationSection(apiClient, cardContainer);
    auto *rssSection = new RssNavigationSection(apiClient, cardContainer);
    auto *sourcesSection = new NavigationCard(
        "Quellen", Icons::get(Icons::Bookmark), cardContainer
    );
    auto *textCollectionSection = new NavigationCard(
        "Textsammlungen", Icons::get(Icons::Quotes), cardContainer
    );
    auto *booksSection = new NavigationCard("Bücher", Icons::get(Icons::Book), cardContainer);
    auto *mediaSection = new MediaNavigationSection(cardContainer);
    auto *gallerySection = new NavigationCard("Galerie", Icons::get(Icons::Gallery), cardContainer);
    auto *danceSection = new NavigationCard("Tanz", Icons::get(Icons::Dance), cardContainer);
    auto *fitnessSection = new NavigationCard("Fitness", Icons::get(Icons::Fitness), cardContainer);
    auto *nutritionSection = new NavigationCard("Ernährung", Icons::get(Icons::Sprout), cardContainer);
    auto *musicSection = new NavigationCard("Musik", Icons::get(Icons::Music), cardContainer);
    auto *filesSection = new NavigationCard("Dateien", Icons::get(Icons::Folder), cardContainer);
    const struct {
        QString key;
        NavigationCard *section;
        bool startsNewGroup = false;
    } mainSections[] = {
        {"contexts", contextsSection},
        {"tasks", tasksSection},
        {"calendar", calendarSection},
        {"ideas", ideasSection},
        {"shopping", shoppingSection},
        {"rss", rssSection},
        {"persons", personsSection},

        {"languages", languagesSection, true},
        {"journal", journalSection},
        {"decisions", decisionJournalSection},
        {"experiments", experimentsSection},
        {"self-image", selfImageSection},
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
        {"nutrition", nutritionSection},
        {"files", filesSection}
    };

    const auto showDecisionsMenu = [this](const QPoint &position) {
        QMenu menu(this);
        menu.addAction(Icons::get(Icons::Add), "Neue Entscheidung", this, &NavigationSidebar::createDecisionRequested);
        menu.exec(position);
    };
    const auto showExperimentsMenu = [this](const QPoint &position) {
        QMenu menu(this);
        menu.addAction(Icons::get(Icons::Add), "Neues Experiment", this, &NavigationSidebar::createExperimentRequested);
        menu.exec(position);
    };
    const auto showSelfImageMenu = [this](const QPoint &position) {
        QMenu menu(this);
        menu.addAction(Icons::get(Icons::Add), "Charaktereigenschaft erstellen", this, &NavigationSidebar::createCharacterTraitRequested);
        menu.addAction(Icons::get(Icons::Add), "Stärke erstellen", this, &NavigationSidebar::createStrengthRequested);
        menu.addAction(Icons::get(Icons::Add), "Schwäche erstellen", this, &NavigationSidebar::createWeaknessRequested);
        menu.addAction(Icons::get(Icons::Add), "Lebensziel erstellen", this, &NavigationSidebar::createLifeGoalRequested);
        menu.addSeparator();
        menu.addAction(Icons::get(Icons::Add), "Prinzip erstellen", this, &NavigationSidebar::createPrincipleRequested);
        menu.addAction(Icons::get(Icons::Add), "Regel erstellen", this, &NavigationSidebar::createPersonalRuleRequested);
        menu.addAction(Icons::get(Icons::Add), "Grenze erstellen", this, &NavigationSidebar::createPersonalBoundaryRequested);
        menu.addSeparator();
        menu.addAction("Archivierte Einträge ein-/ausblenden", this, &NavigationSidebar::toggleSelfImageArchiveRequested);
        menu.exec(position);
    };
    const auto showLanguagesMenu = [this](const QPoint &position) {
        QMenu menu(this);
        menu.addAction(Icons::get(Icons::Add), "Ausdruck erstellen", this,
                       &NavigationSidebar::createExpressionRequested);
        menu.exec(position);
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
    const auto showSourceMenu = [this](const QPoint &position) {
        QMenu menu(this);
        menu.addAction("URL-Quelle", this, &NavigationSidebar::createUrlSourceRequested);
        menu.addAction("Dokumentquelle", this, &NavigationSidebar::createDocumentSourceRequested);
        menu.addSeparator();
        menu.addAction("Kategorien verwalten", this, &NavigationSidebar::manageSourceCategoriesRequested);
        menu.exec(position);
    };
    const auto showFitnessMenu = [this](const QPoint &position) {
        QMenu menu(this);
        menu.addAction(Icons::get(Icons::Add), "Trainingsplan erstellen", this,
                       &NavigationSidebar::createWorkoutPlanRequested);
        menu.exec(position);
    };
    const auto showNutritionMenu = [this](const QPoint &position) {
        QMenu menu(this);
        menu.addAction(Icons::get(Icons::Add), "Neues Rezept", this, &NavigationSidebar::createRecipeRequested);
        menu.exec(position);
    };
    const auto showShoppingMenu = [this](const QPoint &position) {
        QMenu menu(this);
        menu.addAction(Icons::get(Icons::Sprout), "Lebensmittel hinzufügen …", this,
                       &NavigationSidebar::addShoppingFoodRequested);
        menu.addAction(Icons::get(Icons::Category), "Kategorie erstellen", this,
                       &NavigationSidebar::createProductCategoryRequested);
        menu.addAction(Icons::get(Icons::Add), "Kaufentscheidung erstellen", this,
                       &NavigationSidebar::createPurchaseDecisionRequested);
        menu.exec(position);
    };
    for (const auto &[key, section, startsNewGroup] : mainSections) {
        if (startsNewGroup) {
            for (auto *navigationLayout : {cardLayout, compactLayout}) {
                auto *separator = new QFrame(navigationLayout->parentWidget());
                separator->setObjectName("navigationGroupSeparator");
                separator->setFixedHeight(1);
                navigationLayout->addWidget(separator);
            }
        }
        sections.insert(key, section);
        cardLayout->addWidget(section);
        auto *button = section->createCompactButton(compactContainer);
        compactLayout->addWidget(button);
        if (section == decisionJournalSection) {
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(button, &QToolButton::customContextMenuRequested, this,
                    [button, showDecisionsMenu](const QPoint &position) {
                        showDecisionsMenu(button->mapToGlobal(position));
                    });
        }
        if (section == experimentsSection) {
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(button, &QToolButton::customContextMenuRequested, this,
                    [button, showExperimentsMenu](const QPoint &position) {
                        showExperimentsMenu(button->mapToGlobal(position));
                    });
        }
        if (section == selfImageSection) {
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(button, &QToolButton::customContextMenuRequested, this,
                    [button, showSelfImageMenu](const QPoint &position) {
                        showSelfImageMenu(button->mapToGlobal(position));
                    });
        }
        if (section == languagesSection) {
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(button, &QToolButton::customContextMenuRequested, this,
                    [button, showLanguagesMenu](const QPoint &position) {
                        showLanguagesMenu(button->mapToGlobal(position));
                    });
        }
        if (section == personsSection) {
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(button, &QToolButton::customContextMenuRequested, this,
                    [button, showPersonMenu](const QPoint &position) {
                        showPersonMenu(button->mapToGlobal(position));
                    });
        }
        if (section == shoppingSection) {
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(button, &QToolButton::customContextMenuRequested, this,
                    [button, showShoppingMenu](const QPoint &position) {
                        showShoppingMenu(button->mapToGlobal(position));
                    });
        }
        if (section == musicSection) {
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(button, &QToolButton::customContextMenuRequested, this,
                    [button, showMusicMenu](const QPoint &position) {
                        showMusicMenu(button->mapToGlobal(position));
                    });
        }
        if (section == fitnessSection) {
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(button, &QToolButton::customContextMenuRequested, this,
                    [button, showFitnessMenu](const QPoint &position) {
                        showFitnessMenu(button->mapToGlobal(position));
                    });
        }
        if (section == nutritionSection) {
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(button, &QToolButton::customContextMenuRequested, this,
                    [button, showNutritionMenu](const QPoint &position) {
                        showNutritionMenu(button->mapToGlobal(position));
                    });
        }
        if (section == sourcesSection) {
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(button, &QToolButton::customContextMenuRequested, this,
                    [button, showSourceMenu](const QPoint &position) {
                        showSourceMenu(button->mapToGlobal(position));
                    });
        }
    }
    cardLayout->addStretch();
    scrollArea->setWidget(cardContainer);
    compactLayout->addStretch();
    compactScrollArea->setWidget(compactContainer);
    setExpanded(true);

    connect(tasksSection, &TasksNavigationSection::openRequested,
            this, &NavigationSidebar::openTasksRequested);
    connect(personsSection, &NavigationCard::activated, this, &NavigationSidebar::openPersonsRequested);
    connect(shoppingSection, &NavigationCard::activated, this, &NavigationSidebar::openShoppingRequested);
    connect(shoppingSection, &NavigationCard::contextMenuRequested, this, showShoppingMenu);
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
    connect(decisionJournalSection, &NavigationCard::activated, this, &NavigationSidebar::openDecisionJournalRequested);
    connect(decisionJournalSection, &NavigationCard::contextMenuRequested, this, showDecisionsMenu);
    connect(experimentsSection, &NavigationCard::activated, this, &NavigationSidebar::openExperimentsRequested);
    connect(experimentsSection, &NavigationCard::contextMenuRequested, this, showExperimentsMenu);
    connect(selfImageSection, &NavigationCard::activated, this, &NavigationSidebar::openSelfImageRequested);
    connect(selfImageSection, &NavigationCard::contextMenuRequested, this, showSelfImageMenu);
    connect(languagesSection, &NavigationCard::activated, this, &NavigationSidebar::openLanguagesRequested);
    connect(languagesSection, &NavigationCard::contextMenuRequested, this, showLanguagesMenu);
    connect(ideasSection, &IdeasNavigationSection::openRequested,
            this, &NavigationSidebar::openIdeasRequested);
    connect(learningSection, &LearningNavigationSection::openRequested,
            this, &NavigationSidebar::openLearningRequested);
    connect(learningSection, &LearningNavigationSection::createFlashcardRequested,
            this, &NavigationSidebar::createFlashcardRequested);
    connect(learningSection, &LearningNavigationSection::createSetRequested,
            this, &NavigationSidebar::createLearningSetRequested);
    connect(rssSection, &RssNavigationSection::openRequested,
            this, &NavigationSidebar::openRssRequested);
    connect(sourcesSection, &NavigationCard::activated,
            this, &NavigationSidebar::openSourcesRequested);
    connect(sourcesSection, &NavigationCard::contextMenuRequested, this, showSourceMenu);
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
    connect(gallerySection, &NavigationCard::activated, this, &NavigationSidebar::openGalleryRequested);
    connect(danceSection, &NavigationCard::activated, this, &NavigationSidebar::openDanceRequested);
    connect(fitnessSection, &NavigationCard::activated, this, &NavigationSidebar::openFitnessRequested);
    connect(nutritionSection, &NavigationCard::activated, this, &NavigationSidebar::openNutritionRequested);
    connect(nutritionSection, &NavigationCard::contextMenuRequested, this, showNutritionMenu);
    connect(fitnessSection, &NavigationCard::contextMenuRequested, this, showFitnessMenu);
    connect(gallerySection, &NavigationCard::contextMenuRequested, this, [this](const QPoint &position) {
        QMenu menu(this);
        menu.addAction(Icons::get(Icons::Add), "Medium hinzufügen", this, &NavigationSidebar::importGalleryMediaRequested);
        menu.addAction(Icons::get(Icons::Add), "Kunstwerk hinzufügen", this, &NavigationSidebar::addArtworkRequested);
        menu.addAction(Icons::get(Icons::Images), "Icon hinzufügen", this, &NavigationSidebar::importGalleryIconRequested);
        menu.addAction(Icons::get(Icons::Folder), "Album erstellen", this, &NavigationSidebar::createGalleryAlbumRequested);
        menu.exec(position);
    });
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
    connect(domainNotesSection, &NavigationCard::activated,
            this, &NavigationSidebar::openDomainNotesRequested);
}

void NavigationSidebar::setExpanded(const bool expanded) {
    navigationPages->setCurrentIndex(expanded ? 0 : 1);
    setFixedWidth(expanded ? 220 : Theme::metric("compactNavigationWidth"));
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
