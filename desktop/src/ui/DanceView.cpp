#include "DanceView.h"

#include "../api/ApiClient.h"
#include "CatalogWidgets.h"
#include "DanceEditDialog.h"
#include "FlowLayout.h"
#include "Theme.h"
#include "VideoPlayer.h"
#include "WorkspaceSplitter.h"
#include "resources/Icons.h"

#include <QCollator>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QToolButton>

#include <algorithm>
#include <utility>

Q_DECLARE_METATYPE(DanceCard)

namespace {
constexpr int cardRole = Qt::UserRole + 1;
constexpr int countRole = Qt::UserRole + 2;
constexpr int sidebarRowHeight = catalogSidebarRowHeight + 2;
constexpr int defaultCardWidth = 174;
using ThumbnailLookup = std::function<QPixmap(const DanceCard &)>;

void styleFont(QWidget &widget, const char *size, const char *weight = "fontWeightNormal") {
    auto font = widget.font();
    font.setPixelSize(Theme::metric(size));
    font.setWeight(Theme::fontWeight(weight));
    widget.setFont(font);
}

QLabel *notice(QWidget *parent) {
    auto *label = new QLabel(parent);
    label->setWordWrap(true);
    label->setStyleSheet(Theme::style("color: ${textSecondary};"));
    label->hide();
    return label;
}

QComboBox *compactCombo(QWidget *parent, const QString &name) {
    auto *combo = new QComboBox(parent);
    combo->setAccessibleName(name);
    combo->setToolTip(name);
    combo->setMinimumHeight(Theme::metric("compactFieldHeight"));
    combo->setStyleSheet(Theme::style(Theme::comboPopup));
    return combo;
}

QToolButton *toggle(QWidget *parent, const QString &text) {
    auto *button = new QToolButton(parent);
    button->setText(text);
    button->setCheckable(true);
    button->setStyleSheet(Theme::style(R"(
        QToolButton {
            background: ${surfaceRaised};
            color: ${textSecondary};
            border: ${borderWidth}px solid ${borderSubtle};
            border-radius: ${radiusSm}px;
            padding: ${spaceXs}px ${spaceSm}px;
        }
        QToolButton:hover { background: ${stateHover}; }
        QToolButton:checked {
            background: ${statePressed};
            color: ${textPrimary};
            border-color: ${accent};
        }
        QToolButton:focus { border-color: ${borderFocus}; }
    )"));
    return button;
}

QString countLabel(const qsizetype count) {
    return count == 1 ? QStringLiteral("1 Tanzbewegung") : QStringLiteral("%1 Tanzbewegungen").arg(count);
}

bool targetReached(const DanceFields &fields) {
    return fields.currentLevelId && fields.targetLevelId && *fields.currentLevelId >= *fields.targetLevelId;
}

class DanceStyleRow final : public QStyledItemDelegate {
public:
    explicit DanceStyleRow(QListWidget &list) : QStyledItemDelegate(&list), list(list) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return {list.viewport()->width(), sidebarRowHeight};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const QRect row(0, option.rect.top(), list.viewport()->width(), sidebarRowHeight);
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        const int inset = Theme::metric("spaceMd");
        const auto content = row.adjusted(inset, 0, -inset, 0);
        const auto count = index.data(countRole).toString();

        painter->save();
        if (selected || option.state.testFlag(QStyle::State_MouseOver)) {
            painter->fillRect(row, Theme::color(selected ? "statePressed" : "surfaceRaised"));
        }
        if (selected) {
            painter->fillRect(row.left(), row.top(), Theme::metric("accentBorderWidth"), row.height(),
                              Theme::color("accent"));
        }
        auto font = option.font;
        font.setPixelSize(Theme::metric("fontDocumentReading"));
        painter->setFont(font);
        painter->setPen(Theme::color("textSecondary"));
        painter->drawText(content, Qt::AlignVCenter | Qt::AlignRight, count);
        const int countWidth = QFontMetrics(font).horizontalAdvance(count);
        font.setPixelSize(Theme::metric("fontDocumentReading") + 1);
        if (selected) font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        painter->setFont(font);
        painter->setPen(Theme::color("textPrimary"));
        const auto label = content.adjusted(0, 0, -countWidth - inset, 0);
        painter->drawText(label, Qt::AlignVCenter | Qt::TextSingleLine,
                          QFontMetrics(font).elidedText(index.data().toString(), Qt::ElideRight, label.width()));
        painter->restore();
    }

private:
    QListWidget &list;
};

int previewHeight(const int width) {
    return width * 9 / 16;
}

int footerHeight() {
    return Theme::metric("spaceSm") * 2 + Theme::metric("ratingBadgeRowHeight") * 2
           + Theme::metric("ratingBadgeHeight");
}
}

class DanceGrid final : public CatalogGrid {
public:
    DanceGrid(QWidget *parent, const QString &name) : CatalogGrid(parent, name) {
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setStyleSheet(Theme::style(Theme::transparentListBackground));
    }

    void setPreferredWidth(const int width) {
        preferredWidth = width;
        fitRows();
    }

    void fitRows() {
        updateGridSize();
        const int columns = qMax(1, (viewport()->width() - 1) / gridSize().width());
        const int rows = (count() + columns - 1) / columns;
        const int height = rows * gridSize().height();
        if (minimumHeight() != height) setFixedHeight(height);
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        CatalogGrid::resizeEvent(event);
        fitRows();
    }

    QSize gridSizeForWidth(const int available) const override {
        const int gap = Theme::metric("spaceMd");
        const int columns = qMax(1, available / (preferredWidth + gap));
        const int width = available / columns;
        return {width, previewHeight(qMax(1, width - gap)) + footerHeight() + gap};
    }

private:
    int preferredWidth = defaultCardWidth;
};

namespace {
class DanceTile final : public QStyledItemDelegate {
public:
    DanceTile(DanceGrid &grid, const QHash<int, QString> &levels, ThumbnailLookup preview)
        : QStyledItemDelegate(&grid), grid(grid), levels(levels), preview(std::move(preview)) {}

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return grid.gridSize();
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        const int gap = Theme::metric("spaceMd");
        const int radius = Theme::metric("radiusMd");
        const int width = qMax(1, option.rect.width() - gap);
        const QRect image(option.rect.topLeft(), QSize(width, previewHeight(width)));
        const QRect footer(image.left(), image.bottom() + 1, width, footerHeight());
        const QRect cardRect = image.united(footer);
        const auto card = index.data(cardRole).value<DanceCard>();
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
        const bool focused = option.state.testFlag(QStyle::State_HasFocus);

        QPainterPath outline;
        outline.addRoundedRect(QRectF(cardRect), radius, radius);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setClipPath(outline, Qt::IntersectClip);
        painter->fillRect(image, Theme::color("surfaceInput"));
        const auto pixmap = preview(card);
        if (!pixmap.isNull()) {
            painter->setRenderHint(QPainter::SmoothPixmapTransform);
            const auto sourceSize = image.size().scaled(pixmap.size(), Qt::KeepAspectRatio);
            const QRect source(QPoint((pixmap.width() - sourceSize.width()) / 2,
                                      (pixmap.height() - sourceSize.height()) / 2), sourceSize);
            painter->drawPixmap(image, pixmap, source);
        }
        if (card.fields.isFavorite) paintFavorite(*painter, image);
        painter->fillRect(footer, Theme::color(hovered ? "surfaceInput" : "surfaceRaised"));
        paintFooter(*painter, option.font, footer, card.fields);
        painter->restore();

        if (selected || focused) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setBrush(Qt::NoBrush);
            painter->setPen(Theme::color(selected ? "accent" : "borderFocus"));
            painter->drawRoundedRect(QRectF(cardRect).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
            painter->restore();
        }
    }

private:
    static void paintFavorite(QPainter &painter, const QRect &image) {
        const int inset = Theme::metric("spaceSm");
        const int padding = Theme::metric("spaceXs");
        const QSize iconSize = Theme::iconSize("iconStandard");
        const QSize size = iconSize + QSize(2 * padding, 2 * padding);
        const QRect backing(image.right() + 1 - inset - size.width(), image.top() + inset,
                            size.width(), size.height());
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(27, 28, 34, 196));
        const int radius = Theme::metric("radiusSm");
        painter.drawRoundedRect(backing, radius, radius);
        static const auto heart = Icons::get(Icons::Favorite, Theme::color("textPrimary"));
        heart.paint(&painter, backing.adjusted(padding, padding, -padding, -padding));
    }

    void paintFooter(QPainter &painter, QFont font, const QRect &footer, const DanceFields &fields) const {
        const int inset = Theme::metric("spaceSm");
        const int rowHeight = Theme::metric("ratingBadgeRowHeight");
        const auto content = footer.adjusted(inset, inset, -inset, -inset);
        const QRect title(content.topLeft(), QSize(content.width(), rowHeight));
        const int flags = Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine;
        font.setPixelSize(Theme::metric("fontTitle"));
        font.setWeight(Theme::fontWeight("fontWeightMedium"));
        painter.setFont(font);
        painter.setPen(Theme::color("textPrimary"));
        painter.drawText(title, flags, QFontMetrics(font).elidedText(fields.name, Qt::ElideRight, title.width()));

        const QRect description = title.translated(0, rowHeight);
        font.setPixelSize(Theme::metric("fontCaption"));
        font.setWeight(Theme::fontWeight("fontWeightNormal"));
        painter.setFont(font);
        painter.setPen(Theme::color("textSecondary"));
        if (fields.notes) {
            painter.drawText(description, flags, QFontMetrics(font).elidedText(
                fields.notes->simplified(), Qt::ElideRight, description.width()));
        }
        paintLevels(painter, content.adjusted(0, 2 * rowHeight, 0, 0), fields);
    }

    void paintLevels(QPainter &painter, const QRect &row, const DanceFields &fields) const {
        const QString current = fields.currentLevelId ? levels.value(*fields.currentLevelId) : QString();
        const QString target = fields.targetLevelId ? levels.value(*fields.targetLevelId) : QString();
        const QFontMetrics metrics(painter.font());
        const int padding = Theme::metric("spaceXs");
        const int radius = Theme::metric("radiusSm");
        const QString arrow = QStringLiteral(" → ");
        const int arrowWidth = current.isEmpty() || target.isEmpty() ? 0 : metrics.horizontalAdvance(arrow);
        const auto labelWidth = [&](const QString &label) {
            return label.isEmpty() ? 0 : metrics.horizontalAdvance(label) + 2 * padding;
        };
        int currentWidth = labelWidth(current);
        int targetWidth = labelWidth(target);
        const int available = row.width() - arrowWidth;
        if (currentWidth + targetWidth > available) {
            const int half = available / 2;
            currentWidth = qMin(currentWidth, available - qMin(targetWidth, half));
            targetWidth = qMin(targetWidth, available - currentWidth);
        }

        const auto badge = [&](const QString &name, const int left, const int width, QColor color) {
            if (name.isEmpty() || width <= 2 * padding) return;
            const QRect rect(left, row.top(), width, row.height());
            auto fill = color;
            fill.setAlpha(32);
            painter.setBrush(fill);
            painter.setPen(Qt::NoPen);
            painter.drawRoundedRect(rect, radius, radius);
            painter.setPen(color);
            painter.drawText(rect.adjusted(padding, 0, -padding, 0), Qt::AlignCenter,
                             metrics.elidedText(name, Qt::ElideRight, width - 2 * padding));
        };

        badge(current, row.left(), currentWidth, Theme::color("accent"));
        if (arrowWidth > 0) {
            painter.setPen(Theme::color("textSecondary"));
            painter.drawText(QRect(row.left() + currentWidth, row.top(), arrowWidth, row.height()),
                             Qt::AlignCenter | Qt::TextSingleLine, arrow);
        }
        badge(target, row.left() + currentWidth + arrowWidth, targetWidth,
              Theme::color(targetReached(fields) ? "statusCompleted" : "pursuitTarget"));
    }

    DanceGrid &grid;
    const QHash<int, QString> &levels;
    ThumbnailLookup preview;
};
}

DanceView::DanceView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client) {
    const int gap = Theme::metric("spaceMd");
    const int inset = Theme::metric("spaceSm");
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *sidebar = new QWidget(this);
    sidebar->setFixedWidth(catalogSidebarWidth);
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(0, gap, 0, gap);
    sidebarLayout->setSpacing(inset);
    auto *sidebarTitle = new QLabel("Tanzstile", sidebar);
    sidebarTitle->setContentsMargins(gap, 0, gap, 0);
    styleFont(*sidebarTitle, "fontTitle", "fontWeightEmphasis");
    sidebarLayout->addWidget(sidebarTitle);
    genres = createCatalogSidebarList(sidebar, "Tanzstile");
    auto *defaultDelegate = genres->itemDelegate();
    genres->setItemDelegate(new DanceStyleRow(*genres));
    delete defaultDelegate;
    auto *all = new QListWidgetItem("Alle Tanzstile", genres);
    all->setData(Qt::UserRole, 0);
    genres->setCurrentItem(all);
    sidebarLayout->addWidget(genres, 1);
    genreNotice = notice(sidebar);
    genreNotice->setContentsMargins(gap, 0, gap, 0);
    sidebarLayout->addWidget(genreNotice);
    layout->addWidget(sidebar);
    auto *separator = new QWidget(this);
    separator->setFixedWidth(Theme::metric("borderWidth"));
    separator->setStyleSheet(Theme::style("background: ${borderSubtle};"));
    layout->addWidget(separator);

    splitter = new WorkspaceSplitter(Qt::Horizontal, this);
    splitter->setOpaqueResize(true);
    layout->addWidget(splitter, 1);
    auto *overview = new QWidget(splitter);
    auto *overviewLayout = new QVBoxLayout(overview);
    overviewLayout->setContentsMargins(gap, gap, 0, gap);
    overviewLayout->setSpacing(inset);

    auto *overviewHeader = new QWidget(overview);
    auto *headerLayout = new QVBoxLayout(overviewHeader);
    headerLayout->setContentsMargins(0, 0, gap, 0);
    headerLayout->setSpacing(inset);
    auto *heading = new QHBoxLayout;
    styleName = new QLabel(all->text(), overviewHeader);
    styleName->setTextFormat(Qt::PlainText);
    styleName->setWordWrap(true);
    styleFont(*styleName, "fontHeading", "fontWeightEmphasis");
    heading->addWidget(styleName, 1);
    moveCount = notice(overviewHeader);
    heading->addWidget(moveCount);
    headerLayout->addLayout(heading);

    auto *controls = new FlowLayout;
    search = new QLineEdit(overviewHeader);
    search->setStyleSheet(Theme::style(Theme::searchField));
    search->setMinimumHeight(Theme::metric("compactFieldHeight"));
    search->setPlaceholderText("Bewegung suchen");
    search->setAccessibleName("Bewegungen suchen");
    search->setClearButtonEnabled(true);
    sortOrder = compactCombo(overviewHeader, "Sortierung");
    sortOrder->addItems({"Katalogreihenfolge", "Name A–Z", "Name Z–A"});
    gridSize = compactCombo(overviewHeader, "Rastergröße");
    gridSize->addItem("Raster S", 150);
    gridSize->addItem("Raster M", defaultCardWidth);
    gridSize->addItem("Raster L", 230);
    gridSize->setCurrentIndex(1);
    controls->addWidget(search);
    controls->addWidget(sortOrder);
    controls->addWidget(gridSize);
    headerLayout->addLayout(controls);

    auto *filters = new FlowLayout;
    favoritesOnly = toggle(overviewHeader, "Favoriten");
    withTarget = toggle(overviewHeader, "Mit Ziel");
    openTarget = toggle(overviewHeader, "Ziel offen");
    reachedTarget = toggle(overviewHeader, "Ziel erreicht");
    unrated = toggle(overviewHeader, "Nicht bewertet");
    for (auto *filter : {favoritesOnly, withTarget, openTarget, reachedTarget, unrated}) {
        filters->addWidget(filter);
        connect(filter, &QToolButton::toggled, this, &DanceView::refreshCards);
    }
    headerLayout->addLayout(filters);
    overviewLayout->addWidget(overviewHeader);

    cardsNotice = notice(overview);
    cardsNotice->setText("Tänze werden geladen …");
    cardsNotice->show();
    overviewLayout->addWidget(cardsNotice);
    cardScroll = new QScrollArea(overview);
    cardScroll->setAccessibleName("Tanzbewegungen");
    cardScroll->setWidgetResizable(true);
    cardScroll->setFrameShape(QFrame::NoFrame);
    cardScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    cardScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    cardScroll->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    auto *cardContent = new QWidget(cardScroll);
    auto *cardLayout = new QVBoxLayout(cardContent);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    cardLayout->setSpacing(0);

    const auto addGroup = [this, cardContent, cardLayout](const QString &type, const QString &label) {
        auto *title = notice(cardContent);
        title->setText(label);
        title->setContentsMargins(0, 0, 0, Theme::metric("spaceSm"));
        styleFont(*title, "fontBody", "fontWeightMedium");
        cardLayout->addWidget(title);

        auto *grid = new DanceGrid(cardContent, label.isEmpty() ? QStringLiteral("Tänze") : label);
        grid->setContextMenuPolicy(Qt::CustomContextMenu);
        grid->setItemDelegate(new DanceTile(*grid, levelNames, [this](const DanceCard &card) {
            return thumbnail(card);
        }));
        grid->hide();
        cardLayout->addWidget(grid);
        const auto open = [this](QListWidgetItem *item) { openDetails(*item); };
        connect(grid, &QListWidget::itemClicked, this, open);
        connect(grid, &QListWidget::itemActivated, this, open);
        connect(grid, &QListWidget::customContextMenuRequested, this, [this, grid](const QPoint &position) {
            showCardMenu(*grid, position);
        });
        connect(grid, &QListWidget::currentItemChanged, this, [this, grid](QListWidgetItem *item) {
            if (!item || !grid->hasFocus()) return;
            const auto rect = grid->visualItemRect(item);
            const auto position = grid->viewport()->mapTo(cardScroll->widget(), rect.center());
            cardScroll->ensureVisible(position.x(), position.y(), 0, rect.height() / 2);
        });
        return CardGroup{type, title, grid};
    };
    groups = {addGroup("sBM", "Grundbewegungen"), addGroup("sFM", "Fortgeschrittene Bewegungen"),
              addGroup({}, {})};
    cardLayout->addStretch();
    cardScroll->setWidget(cardContent);
    overviewLayout->addWidget(cardScroll, 1);
    splitter->addWidget(overview);

    detail = new QScrollArea(splitter);
    detail->setAccessibleName("Tanzdetails");
    detail->setMinimumWidth(280);
    detail->setWidgetResizable(true);
    detail->setFrameShape(QFrame::NoFrame);
    detail->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    detail->setStyleSheet(Theme::style(Theme::transparentScrollArea));
    auto *content = new QWidget(detail);
    auto *detailLayout = new QVBoxLayout(content);
    detailLayout->setContentsMargins(gap, gap, gap, gap);
    detailLayout->setSpacing(gap);

    auto *detailHeader = new QVBoxLayout;
    detailHeader->setSpacing(Theme::metric("spaceTight"));
    danceName = new QLabel(content);
    danceName->setTextFormat(Qt::PlainText);
    danceName->setWordWrap(true);
    styleFont(*danceName, "fontDisplay", "fontWeightEmphasis");
    detailHeader->addWidget(danceName);
    danceStyle = notice(content);
    danceStyle->setTextFormat(Qt::PlainText);
    styleFont(*danceStyle, "fontBody");
    detailHeader->addWidget(danceStyle);
    detailLayout->addLayout(detailHeader);

    auto *videoControls = new QHBoxLayout;
    videoControls->setSpacing(inset);
    tempoSelector = compactCombo(content, "Tempo in BPM");
    tempoSelector->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    tempoSelector->hide();
    videoControls->addWidget(tempoSelector);
    videoControls->addStretch();
    cameraLayoutToggle = toggle(content, {});
    cameraLayoutToggle->setIcon(Icons::get(Icons::SplitRight));
    cameraLayoutToggle->setIconSize(Theme::iconSize("iconStandard"));
    cameraLayoutToggle->setAccessibleName("Kameraansichten nebeneinander");
    cameraLayoutToggle->setToolTip("Kameraansichten nebeneinander");
    cameraLayoutToggle->hide();
    videoControls->addWidget(cameraLayoutToggle);
    detailLayout->addLayout(videoControls);

    detailNotice = notice(content);
    detailLayout->addWidget(detailNotice);
    cameraLayout = new QVBoxLayout;
    cameraLayout->setSpacing(gap);
    detailLayout->addLayout(cameraLayout);
    const auto addCamera = [this, content, inset](CameraPanel &camera, const QString &title) {
        camera.cameraTitle = title;
        camera.section = new QWidget(content);
        camera.section->setObjectName("danceCamera");
        camera.section->setStyleSheet(Theme::style("QWidget#danceCamera { background: ${surfaceRaised}; }"));
        auto *panel = new QVBoxLayout(camera.section);
        panel->setContentsMargins(inset, inset, inset, inset);
        panel->setSpacing(Theme::metric("spaceXs"));
        auto *cameraHeader = new QHBoxLayout;
        auto *label = new QLabel(title, camera.section);
        label->setWordWrap(true);
        styleFont(*label, "fontBody", "fontWeightMedium");
        cameraHeader->addWidget(label, 1);
        auto *open = new QToolButton(camera.section);
        open->setAutoRaise(true);
        open->setIcon(Icons::get(Icons::Open));
        open->setIconSize(Theme::iconSize("iconStandard"));
        open->setToolTip("Im Tab öffnen");
        open->setAccessibleName(QStringLiteral("%1 im Tab öffnen").arg(title));
        cameraHeader->addWidget(open, 0, Qt::AlignTop);
        panel->addLayout(cameraHeader);
        camera.player = new VideoPlayer(camera.section);
        panel->addWidget(camera.player);
        cameraLayout->addWidget(camera.section, 1, Qt::AlignTop);
        connect(open, &QToolButton::clicked, this, [this, &camera] {
            auto tabTitle = danceName->text();
            if (tempos.size() > 1) tabTitle += QStringLiteral(" · ") + tempoSelector->currentText();
            emit videoRequested(camera.assetId, tabTitle + QStringLiteral(" · ") + camera.cameraTitle);
        });
    };
    addCamera(frontCamera, "Vorderansicht – Kamera 1");
    addCamera(sideCamera, "Seitenansicht – Kamera 2");
    detailLayout->addStretch();
    detail->setWidget(content);
    splitter->addWidget(detail);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    detail->hide();

    connect(tempoSelector, &QComboBox::currentIndexChanged, this, &DanceView::showTempo);
    connect(cameraLayoutToggle, &QToolButton::toggled, this, [this](const bool sideBySide) {
        cameraLayout->setDirection(sideBySide ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
        cameraLayoutToggle->setIcon(Icons::get(sideBySide ? Icons::SplitDown : Icons::SplitRight));
        cameraLayoutToggle->setToolTip(sideBySide ? "Kameraansichten untereinander" : "Kameraansichten nebeneinander");
        cameraLayoutToggle->setAccessibleName(cameraLayoutToggle->toolTip());
    });
    connect(genres, &QListWidget::currentItemChanged, this, [this] {
        closeDetails();
        cardScroll->verticalScrollBar()->setValue(0);
        refreshCards();
    });
    connect(search, &QLineEdit::textChanged, this, &DanceView::refreshCards);
    connect(sortOrder, &QComboBox::currentIndexChanged, this, &DanceView::refreshCards);
    connect(gridSize, &QComboBox::currentIndexChanged, this, [this] {
        for (const auto &group : groups) {
            group.grid->setPreferredWidth(gridSize->currentData().toInt());
        }
    });

    apiClient.getDanceGenres(*this, [this](std::optional<std::vector<DanceGenre>> result) {
        if (!result) {
            genreNotice->setText("Tanzstile konnten nicht geladen werden.");
            genreNotice->show();
            return;
        }
        for (const auto &genre : *result) {
            genreNames.insert(genre.id, genre.name);
            auto *item = new QListWidgetItem(genre.name, genres);
            item->setData(Qt::UserRole, genre.id);
        }
        if (activeDanceEntityId != 0 && catalog) {
            const auto active = std::ranges::find(*catalog, activeDanceEntityId, &DanceCard::entityId);
            if (active != catalog->end()) {
                danceStyle->setText(genreNames.value(active->genreId));
                danceStyle->setVisible(!danceStyle->text().isEmpty());
            }
        }
        refreshCards();
    });
    apiClient.getDanceMasteryLevels(*this, [this](auto levels) {
        masteryLevels = std::move(levels);
        if (masteryLevels) {
            for (const auto &level : *masteryLevels) levelNames.insert(level.id, level.name);
            refreshCards();
        }
    });
    apiClient.getDanceCards(0, *this, [this](auto result) {
        if (!result) {
            cardsNotice->setText("Tänze konnten nicht geladen werden.");
            return;
        }
        catalog = std::move(result);
        refreshCards();
    });
}

void DanceView::refreshCards() {
    const auto *selected = genres->currentItem();
    const int genreId = selected ? selected->data(Qt::UserRole).toInt() : 0;
    if (selected) styleName->setText(selected->text());
    if (!catalog) return;

    QHash<int, int> counts;
    std::vector<const DanceCard *> matches;
    const QString query = search->text().trimmed();
    for (const auto &card : *catalog) {
        ++counts[card.genreId];
        const auto &fields = card.fields;
        if (genreId != 0 && card.genreId != genreId) continue;
        if (!query.isEmpty() && !fields.name.contains(query, Qt::CaseInsensitive)
            && !(fields.notes && fields.notes->contains(query, Qt::CaseInsensitive))) continue;
        if (favoritesOnly->isChecked() && !fields.isFavorite) continue;
        if (withTarget->isChecked() && !fields.targetLevelId) continue;
        if (unrated->isChecked() && fields.currentLevelId) continue;
        if (openTarget->isChecked() || reachedTarget->isChecked()) {
            if (!fields.targetLevelId) continue;
            if (targetReached(fields) ? !reachedTarget->isChecked() : !openTarget->isChecked()) continue;
        }
        matches.push_back(&card);
    }

    const auto total = static_cast<qsizetype>(catalog->size());
    for (int row = 0; row < genres->count(); ++row) {
        auto *item = genres->item(row);
        const int id = item->data(Qt::UserRole).toInt();
        const qsizetype count = id == 0 ? total : counts.value(id);
        item->setData(countRole, count);
        item->setData(Qt::AccessibleTextRole, QStringLiteral("%1, %2").arg(item->text(), countLabel(count)));
    }

    const qsizetype styleTotal = genreId == 0 ? total : counts.value(genreId);
    const auto visible = static_cast<qsizetype>(matches.size());
    moveCount->setText(visible == styleTotal ? countLabel(visible)
                      : QStringLiteral("%1 von %2").arg(visible).arg(countLabel(styleTotal)));
    moveCount->show();
    cardsNotice->setText(styleTotal == 0 ? "Keine Tänze vorhanden." : "Keine passenden Tanzbewegungen.");
    cardsNotice->setVisible(matches.empty());

    if (sortOrder->currentIndex() != 0) {
        QCollator collator;
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        collator.setNumericMode(true);
        const bool descending = sortOrder->currentIndex() == 2;
        std::ranges::stable_sort(matches, [&](const DanceCard *left, const DanceCard *right) {
            return descending ? collator.compare(right->fields.name, left->fields.name) < 0
                              : collator.compare(left->fields.name, right->fields.name) < 0;
        });
    }

    const int scroll = cardScroll->verticalScrollBar()->value();
    bool activeVisible = false;
    for (auto &group : groups) {
        const QSignalBlocker blocker(group.grid);
        group.grid->clear();
        for (const auto *card : matches) {
            const bool knownType = card->danceTypeCode == groups[0].type || card->danceTypeCode == groups[1].type;
            if (group.type.isEmpty() ? knownType : group.type != card->danceTypeCode) continue;
            auto *item = new QListWidgetItem(card->fields.name, group.grid);
            item->setData(cardRole, QVariant::fromValue(*card));
            const auto &fields = card->fields;
            QStringList description;
            if (fields.notes) description.append(*fields.notes);
            QStringList levels;
            if (fields.currentLevelId && levelNames.contains(*fields.currentLevelId)) {
                levels.append(levelNames.value(*fields.currentLevelId));
            }
            if (fields.targetLevelId && levelNames.contains(*fields.targetLevelId)) {
                levels.append(levelNames.value(*fields.targetLevelId));
            }
            if (!levels.isEmpty()) description.append(levels.join(QStringLiteral(" → ")));
            if (!description.isEmpty()) {
                item->setData(Qt::AccessibleDescriptionRole, description.join('\n'));
                QStringList escaped;
                for (const auto &line : description) escaped.append(line.toHtmlEscaped());
                item->setToolTip(QStringLiteral("<p>%1</p>").arg(escaped.join(QStringLiteral("<br>"))));
            }
            if (card->entityId == activeDanceEntityId) {
                group.grid->setCurrentItem(item);
                activeVisible = true;
            }
        }
        const bool populated = group.grid->count() > 0;
        group.heading->setVisible(populated && !group.type.isEmpty());
        group.grid->setVisible(populated);
        if (populated) group.grid->fitRows();
    }
    if (!activeVisible && activeDanceEntityId != 0) closeDetails();
    cardScroll->verticalScrollBar()->setValue(scroll);
}

void DanceView::showCardMenu(const QListWidget &grid, const QPoint &position) {
    const auto *item = grid.itemAt(position);
    if (!item || openingEditor) return;
    const auto card = item->data(cardRole).value<DanceCard>();

    QMenu menu(this);
    const auto *edit = menu.addAction(Icons::get(Icons::Edit), "Tanz bearbeiten");
    if (menu.exec(grid.viewport()->mapToGlobal(position)) != edit) return;

    openingEditor = true;
    const auto openEditor = [this, card](const std::optional<std::vector<DanceMasteryLevel>> &levels) {
        if (!levels) {
            openingEditor = false;
            QMessageBox::warning(this, "Tanz bearbeiten", "Die Beherrschungsgrade konnten nicht geladen werden.");
            return;
        }
        const auto saved = showDanceEditDialog(this, apiClient, card.entityId, card.fields, *levels);
        openingEditor = false;
        if (!saved) return;

        const auto existing = std::ranges::find(*catalog, card.entityId, &DanceCard::entityId);
        if (existing != catalog->end()) existing->fields = *saved;
        if (activeDanceEntityId == card.entityId) danceName->setText(saved->name);
        refreshCards();
    };
    if (masteryLevels) {
        openEditor(masteryLevels);
    } else {
        apiClient.getDanceMasteryLevels(*this, [this, openEditor](auto levels) {
            masteryLevels = std::move(levels);
            if (masteryLevels) {
                for (const auto &level : *masteryLevels) levelNames.insert(level.id, level.name);
                repaintCards();
            }
            openEditor(masteryLevels);
        });
    }
}

void DanceView::openDetails(const QListWidgetItem &item) {
    const auto card = item.data(cardRole).value<DanceCard>();
    for (const auto &group : groups) {
        if (group.grid != item.listWidget()) group.grid->clearSelection();
    }
    const int entityId = card.entityId;
    if (activeDanceEntityId == entityId) return;
    activeDanceEntityId = entityId;
    showTempo(-1);
    tempos.clear();
    {
        const QSignalBlocker blocked(tempoSelector);
        tempoSelector->clear();
    }
    tempoSelector->hide();
    danceName->setText(card.fields.name);
    danceStyle->setText(genreNames.value(card.genreId));
    danceStyle->setVisible(!danceStyle->text().isEmpty());
    detailNotice->setText("Tanzdetails werden geladen …");
    detailNotice->show();
    if (detail->isHidden()) {
        detail->show();
        const int width = detailWidth > 0 ? detailWidth : splitter->width() / 2;
        splitter->setSizes({splitter->width() - width, width});
    }
    detail->verticalScrollBar()->setValue(0);
    apiClient.getDanceDetails(entityId, *this,
        [this, revision = ++detailRevision](std::optional<DanceDetails> result) {
            if (revision != detailRevision) return;
            if (!result) {
                activeDanceEntityId = 0;
                detailNotice->setText("Tanzdetails konnten nicht geladen werden.");
                return;
            }
            tempos = std::move(result->tempos);
            if (tempos.empty()) {
                detailNotice->setText("Für diesen Tanz sind keine Videos vorhanden.");
                return;
            }
            detailNotice->hide();
            std::ranges::sort(tempos, {}, &DanceTempo::bpm);
            {
                const QSignalBlocker blocked(tempoSelector);
                for (const auto &tempo : tempos) {
                    tempoSelector->addItem(QStringLiteral("%1 BPM").arg(tempo.bpm));
                }
            }
            tempoSelector->setEnabled(tempos.size() > 1);
            tempoSelector->show();
            showTempo(0);
        });
}

void DanceView::closeDetails() {
    ++detailRevision;
    activeDanceEntityId = 0;
    showTempo(-1);
    tempos.clear();
    if (!detail->isHidden()) detailWidth = splitter->sizes().at(1);
    detail->hide();
}

void DanceView::showTempo(const int index) {
    const DanceVideo *front = nullptr;
    const DanceVideo *side = nullptr;
    if (index >= 0 && index < static_cast<int>(tempos.size())) {
        for (const auto &video : tempos[index].videos) {
            if (video.camera == "c01") front = &video;
            else if (video.camera == "c02") side = &video;
        }
    }
    const auto setVideo = [](CameraPanel &camera, const DanceVideo *video) {
        if (video) {
            camera.assetId = video->assetId;
            camera.player->setSource(ApiClient::mediaAssetUrl(video->assetId), camera.cameraTitle, {}, video->size);
        } else {
            camera.assetId = 0;
            camera.player->setSource({});
        }
        camera.section->setVisible(video != nullptr);
    };
    setVideo(frontCamera, front);
    setVideo(sideCamera, side);
    cameraLayoutToggle->setVisible(front && side);
}

QPixmap DanceView::thumbnail(const DanceCard &card) {
    const auto *custom = danceThumbnails.object(card.entityId);
    if (custom && !custom->isNull()) return *custom;
    if (card.hasDanceThumbnail && !custom && danceThumbnailRequests.size() < 2
        && !danceThumbnailRequests.contains(card.entityId)) {
        danceThumbnailRequests.insert(card.entityId);
        apiClient.getDanceThumbnail(card.entityId, *this, [this, id = card.entityId](const QPixmap &pixmap) {
            danceThumbnailRequests.remove(id);
            danceThumbnails.insert(id, new QPixmap(pixmap));
            repaintCards();
        });
    }

    const int asset = card.thumbnailAssetId;
    if (asset == 0) return {};
    if (const auto *fallback = assetThumbnails.object(asset)) return *fallback;
    if (assetThumbnailRequests.size() < 8 && !assetThumbnailRequests.contains(asset)) {
        assetThumbnailRequests.insert(asset);
        apiClient.getMediaThumbnail(asset, *this, [this, asset](const QPixmap &pixmap) {
            assetThumbnailRequests.remove(asset);
            assetThumbnails.insert(asset, new QPixmap(pixmap));
            repaintCards();
        });
    }
    return {};
}

void DanceView::repaintCards() {
    for (const auto &group : groups) {
        if (group.grid->isVisible()) group.grid->viewport()->update();
    }
}
