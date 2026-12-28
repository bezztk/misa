#include "NavigationSidebar.h"
#include "resources/Icons.h"
#include "Theme.h"

#include "../api/ApiClient.h"

#include <QAction>
#include <QContextMenuEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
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
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);

    auto *row = new QHBoxLayout(this);
    row->setSpacing(Theme::metric("spaceMd"));

    auto *iconLabel = new QLabel(this);
    iconLabel->setObjectName("navigationCardIcon");
    const int iconSize = Theme::metric("iconNavigation");
    iconLabel->setFixedSize(Theme::metric("sidebarIconWidth"), iconSize);
    iconLabel->setAlignment(Qt::AlignCenter);
    iconLabel->setPixmap(icon.pixmap(iconSize, iconSize));
    iconLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    row->addWidget(iconLabel, 0, Qt::AlignCenter);

    textContainer = new QWidget(this);
    textContainer->setObjectName("navigationCardText");
    textContainer->setAttribute(Qt::WA_TransparentForMouseEvents);
    textContainer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto *textLayout = new QVBoxLayout(textContainer);
    textLayout->setContentsMargins(0, 0, 0, 0);
    textLayout->setSpacing(Theme::metric("spaceTight"));

    auto *titleLabel = new QLabel(title, textContainer);
    titleLabel->setObjectName("navigationCardTitle");
    textLayout->addWidget(titleLabel);

    subtextLabel = new QLabel(textContainer);
    subtextLabel->setObjectName("navigationCardSubtext");
    subtextLabel->hide();
    textLayout->addWidget(subtextLabel);
    row->addWidget(textContainer, 0, Qt::AlignVCenter);
}

void NavigationCard::setExpanded(const bool expanded) {
    const int inset = expanded ? Theme::metric("spaceLg") : 0;
    layout()->setContentsMargins(inset, 0, inset, 0);
    textContainer->setVisible(expanded);
    setFixedHeight(Theme::metric(expanded ? "navigationCardHeight" : "compactNavigationRowHeight"));
    setToolTip(expanded ? QString{} : text());
}

void NavigationCard::setActive(const bool active) {
    setProperty("active", active);
    style()->unpolish(this);
    style()->polish(this);
    update();
}

void NavigationCard::setSubtext(const QString &text) {
    subtextLabel->setText(text);
    subtextLabel->setVisible(!text.isEmpty());
}

void NavigationCard::paintEvent(QPaintEvent *) {
    QStyleOption option;
    option.initFrom(this);
    QPainter painter(this);
    style()->drawPrimitive(QStyle::PE_Widget, &option, &painter, this);
}

void NavigationCard::contextMenuEvent(QContextMenuEvent *event) {
    emit contextMenuRequested(event->reason() == QContextMenuEvent::Keyboard
        ? mapToGlobal(rect().center()) : event->globalPos());
    event->accept();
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
    connect(this, &NavigationCard::clicked,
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
    connect(this, &NavigationCard::clicked,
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
    connect(this, &NavigationCard::clicked,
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
    connect(this, &NavigationCard::clicked,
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
    connect(this, &NavigationCard::clicked, this, &MediaNavigationSection::openRequested);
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
    cardLayout->setContentsMargins(0, 0, 0, Theme::metric("spaceLg"));
    cardLayout->setSpacing(0);

    auto *contextsSection = new NavigationCard(
        "Kontexte", Icons::get(Icons::Category), cardContainer
    );
    auto *tasksSection = new TasksNavigationSection(apiClient, cardContainer);
    auto *calendarSection = new CalendarNavigationSection(cardContainer);
    auto *ideasSection = new IdeasNavigationSection(apiClient, cardContainer);
    auto *shoppingSection = new NavigationCard("Einkauf", Icons::get(Icons::ShoppingCart), cardContainer);
    auto *rssSection = new RssNavigationSection(apiClient, cardContainer);
    auto *personsSection = new NavigationCard("Personen", Icons::get(Icons::Persons), cardContainer);

    auto *languagesSection = new NavigationCard("Sprachen", Icons::get(Icons::Language), cardContainer);
    auto *journalSection = new NavigationCard("Tagebuch", Icons::get(Icons::Journal), cardContainer);
    auto *decisionJournalSection = new NavigationCard("Entscheidungen", Icons::get(Icons::Decisions), cardContainer);
    auto *experimentsSection = new NavigationCard("Experimente", Icons::get(Icons::Experiment), cardContainer);
    auto *selfImageSection = new NavigationCard("Selbstbild", Icons::get(Icons::Person), cardContainer);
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

    auto *mediaSection = new MediaNavigationSection(cardContainer);
    auto *musicSection = new NavigationCard("Musik", Icons::get(Icons::Music), cardContainer);
    auto *gallerySection = new NavigationCard("Galerie", Icons::get(Icons::Gallery), cardContainer);
    auto *danceSection = new NavigationCard("Tanz", Icons::get(Icons::Dance), cardContainer);
    auto *fitnessSection = new NavigationCard("Fitness", Icons::get(Icons::Fitness), cardContainer);
    auto *nutritionSection = new NavigationCard("Ernährung", Icons::get(Icons::Sprout), cardContainer);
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
        menu.addAction(Icons::get(Icons::Add), "Ersetzung erstellen", this,
                       &NavigationSidebar::createExpressionReplacementRequested);
        menu.addAction(Icons::get(Icons::Add), "Kontext erstellen", this,
                       &NavigationSidebar::createLanguageContextRequested);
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
            auto *separator = new QFrame(cardContainer);
            separator->setObjectName("navigationGroupSeparator");
            separator->setFixedHeight(1);
            cardLayout->addWidget(separator);
        }
        sections.insert(key, section);
        cardLayout->addWidget(section);
    }
    cardLayout->addStretch();
    scrollArea->setWidget(cardContainer);
    setExpanded(false);

    connect(tasksSection, &TasksNavigationSection::openRequested,
            this, &NavigationSidebar::openTasksRequested);
    connect(personsSection, &NavigationCard::clicked, this, &NavigationSidebar::openPersonsRequested);
    connect(shoppingSection, &NavigationCard::clicked, this, &NavigationSidebar::openShoppingRequested);
    connect(shoppingSection, &NavigationCard::contextMenuRequested, this, showShoppingMenu);
    connect(personsSection, &NavigationCard::contextMenuRequested, this, showPersonMenu);
    connect(contextsSection, &NavigationCard::clicked,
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
    connect(journalSection, &NavigationCard::clicked, this, &NavigationSidebar::openJournalRequested);
    connect(decisionJournalSection, &NavigationCard::clicked, this, &NavigationSidebar::openDecisionJournalRequested);
    connect(decisionJournalSection, &NavigationCard::contextMenuRequested, this, showDecisionsMenu);
    connect(experimentsSection, &NavigationCard::clicked, this, &NavigationSidebar::openExperimentsRequested);
    connect(experimentsSection, &NavigationCard::contextMenuRequested, this, showExperimentsMenu);
    connect(selfImageSection, &NavigationCard::clicked, this, &NavigationSidebar::openSelfImageRequested);
    connect(selfImageSection, &NavigationCard::contextMenuRequested, this, showSelfImageMenu);
    connect(languagesSection, &NavigationCard::clicked, this, &NavigationSidebar::openLanguagesRequested);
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
    connect(sourcesSection, &NavigationCard::clicked,
            this, &NavigationSidebar::openSourcesRequested);
    connect(sourcesSection, &NavigationCard::contextMenuRequested, this, showSourceMenu);
    connect(textCollectionSection, &NavigationCard::clicked,
            this, &NavigationSidebar::openTextEntriesRequested);
    connect(booksSection, &NavigationCard::clicked,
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
    connect(filesSection, &NavigationCard::clicked,
            this, &NavigationSidebar::openFilesRequested);
    connect(mediaSection, &MediaNavigationSection::importRequested,
            this, &NavigationSidebar::importMediaRequested);
    connect(gallerySection, &NavigationCard::clicked, this, &NavigationSidebar::openGalleryRequested);
    connect(danceSection, &NavigationCard::clicked, this, &NavigationSidebar::openDanceRequested);
    connect(fitnessSection, &NavigationCard::clicked, this, &NavigationSidebar::openFitnessRequested);
    connect(nutritionSection, &NavigationCard::clicked, this, &NavigationSidebar::openNutritionRequested);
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
    connect(musicSection, &NavigationCard::clicked, this, &NavigationSidebar::openMusicRequested);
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
    connect(domainNotesSection, &NavigationCard::clicked,
            this, &NavigationSidebar::openDomainNotesRequested);
}

void NavigationSidebar::setExpanded(const bool expanded) {
    for (auto *section : std::as_const(sections)) {
        section->setExpanded(expanded);
    }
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
