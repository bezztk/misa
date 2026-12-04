#include "DomainView.h"
#include "resources/Icons.h"
#include "Theme.h"
#include "DialogUtils.h"
#include "CommentUi.h"
#include "ContentEditor.h"
#include "DocumentEditor.h"
#include "EmptyState.h"
#include "TaskEditDialog.h"
#include "TaskRelationsDialog.h"
#include "VersionHistoryDialog.h"
#include "WorkspaceSplitter.h"

#include <QAbstractButton>
#include <QAbstractItemModel>
#include <QAbstractScrollArea>
#include <QFrame>
#include <QApplication>
#include <QColor>
#include <QColorDialog>
#include <QComboBox>
#include <QCompleter>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDesktopServices>
#include <QFile>
#include <QFont>
#include <QFormLayout>
#include <QHash>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QListView>
#include <QMargins>
#include <QMenu>
#include <QMessageBox>
#include <QMetaType>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSettings>
#include <QSlider>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVariantAnimation>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>

Q_DECLARE_METATYPE(PursuitGoals)

static constexpr int DOMAIN_ID_ROLE = Qt::UserRole + 1;
static constexpr int HAS_DOCUMENT_ROLE = Qt::UserRole + 2;
static constexpr int FLASHCARD_COUNT_ROLE = Qt::UserRole + 3;
static constexpr int KNOWLEDGE_LEVEL_ROLE = Qt::UserRole + 4;
static constexpr int COMPLETENESS_LEVEL_ROLE = Qt::UserRole + 5;
static constexpr int FLASHCARD_STATUS_ROLE = Qt::UserRole + 6;
static constexpr int VERIFICATION_STATUS_ROLE = Qt::UserRole + 7;
static constexpr int VERIFICATION_LEVEL_ROLE = Qt::UserRole + 8;
static constexpr int NODE_NAME_ROLE = Qt::UserRole + 9;
static constexpr int PURSUIT_ROLE = Qt::UserRole + 11;
static constexpr int TASK_COUNT_ROLE = Qt::UserRole + 13;
static constexpr int DOMAIN_COLOR_ROLE = Qt::UserRole + 15;
static constexpr int DOMAIN_ICON_ROLE = Qt::UserRole + 16;
static constexpr int CONTEXT_ID_ROLE = Qt::UserRole + 17;
static constexpr int DOMAIN_PURSUIT_COUNT_ROLE = Qt::UserRole + 18;
static constexpr int DOMAIN_DOCUMENT_COUNT_ROLE = Qt::UserRole + 19;
static constexpr int FLASHCARD_BACK_ROLE = Qt::UserRole + 1;
static constexpr int SOURCE_URL_ROLE = Qt::UserRole + 1;

static bool hasPursuit(const QModelIndex &index) {
    return index.data(PURSUIT_ROLE).value<PursuitGoals>() != PursuitGoals{};
}

static void setDomainItemAppearance(QStandardItem *item, const MetadataItem &domain) {
    item->setData(domain.color ? QVariant(*domain.color) : QVariant(), DOMAIN_COLOR_ROLE);
    item->setData(domain.icon ? QVariant(*domain.icon) : QVariant(), DOMAIN_ICON_ROLE);
    if (domain.color) {
        item->setForeground(QBrush(QColor(*domain.color)));
    } else {
        item->setData(QVariant(), Qt::ForegroundRole);
    }

    if (!domain.icon) {
        item->setIcon({});
        return;
    }

    QPixmap pixmap;
    pixmap.loadFromData(*domain.icon, "PNG");
    item->setIcon(QIcon(pixmap));
}

class DomainNodeDelegate final : public QStyledItemDelegate {
public:
    DomainNodeDelegate(
        std::function<void(int)> openComments,
        std::function<void()> indicatorPressed,
        QObject *parent
    ) : QStyledItemDelegate(parent),
        openComments(std::move(openComments)),
        indicatorPressed(std::move(indicatorPressed)) {}

    void setContexts(const std::vector<Context> &contexts) {
        contextIcons.clear();
        for (const Context &context : contexts) {
            contextIcons.insert(context.id, contextIcon(context.icon));
        }
    }

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        if (parent()->property("navigationMode").toBool()) {
            size.setHeight(26);
        }
        return size;
    }

    void paint(
        QPainter *painter,
        const QStyleOptionViewItem &option,
        const QModelIndex &index
    ) const override {
        const bool domainRow = index.data(DOMAIN_ID_ROLE).isValid();
        const bool navigationMode = parent()->property("navigationMode").toBool();
        if (domainRow && !navigationMode) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        struct Indicator {
            QString text;
            QColor color;
            QIcon icon;
            int width;
        };
        std::vector<Indicator> indicators;
        QStyleOptionViewItem backgroundOption(option);
        initStyleOption(&backgroundOption, index);
        const QFontMetrics metrics(backgroundOption.font);
        const int iconSize = Theme::metric("iconSmall");
        constexpr int iconTextGap = 3;
        static const QIcon pursuitIcon = Icons::get(Icons::Pursuit);
        const std::array titleIcons{
            contextIcons.value(index.data(CONTEXT_ID_ROLE).toInt()),
            hasPursuit(index) ? pursuitIcon : QIcon{}
        };
        const int titleIconCount = static_cast<int>(std::ranges::count_if(
            titleIcons, [](const QIcon &icon) { return !icon.isNull(); }
        ));

        auto addIconIndicator = [&](const int role, const Icons::Resource &icon,
                                    const QColor &color) {
            const int count = index.data(role).toInt();
            if (count > 0) {
                const QString text = QString::number(count);
                indicators.push_back({
                    text,
                    color,
                    Icons::get(icon),
                    iconSize + iconTextGap + metrics.horizontalAdvance(text)
                });
            }
        };
        const QColor secondaryText = Theme::color("textSecondary");
        addIconIndicator(TASK_COUNT_ROLE, Icons::Checklist, secondaryText);
        if (domainRow) {
            addIconIndicator(DOMAIN_PURSUIT_COUNT_ROLE, Icons::Pursuit, secondaryText);
            addIconIndicator(DOMAIN_DOCUMENT_COUNT_ROLE, Icons::QuillPen, secondaryText);
        } else {
            addIconIndicator(FLASHCARD_COUNT_ROLE, Icons::Layers, Theme::color("info"));
            addIconIndicator(COMMENT_COUNT_ROLE, Icons::Comments, secondaryText);
        }
        if (indicators.empty() && titleIconCount == 0) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        const int gap = navigationMode ? 6 : 10;
        int indicatorWidth = 0;
        for (const Indicator &indicator : indicators) {
            indicatorWidth += indicator.width;
        }
        if (!indicators.empty()) {
            indicatorWidth += gap * (static_cast<int>(indicators.size()) - 1);
        }

        backgroundOption.text.clear();
        backgroundOption.icon = {};
        QStyle *style = option.widget
            ? option.widget->style()
            : QApplication::style();
        style->drawControl(
            QStyle::CE_ItemViewItem,
            &backgroundOption,
            painter,
            option.widget
        );

        const int indicatorLeft = option.rect.right() - indicatorWidth - 5;
        painter->save();
        painter->setClipRect(option.rect, Qt::IntersectClip);
        painter->setFont(backgroundOption.font);
        int contentX = option.rect.left() + 4;
        const QIcon nodeIcon = index.data(Qt::DecorationRole).value<QIcon>();
        if (!nodeIcon.isNull()) {
            nodeIcon.paint(
                painter,
                QRect(
                    contentX,
                    option.rect.top() + (option.rect.height() - iconSize) / 2,
                    iconSize,
                    iconSize
                )
            );
            contentX += iconSize + 5;
        }
        const int contentRight = indicatorLeft - 7;
        const int nameWidth = qMax(0, contentRight - contentX - titleIconCount * (iconSize + iconTextGap));
        const QString name = metrics.elidedText(
            index.data(Qt::DisplayRole).toString(),
            Qt::ElideRight,
            nameWidth
        );
        painter->setPen(
            option.state.testFlag(QStyle::State_Selected)
                ? backgroundOption.palette.color(QPalette::HighlightedText)
                : backgroundOption.palette.color(QPalette::Text)
        );
        painter->drawText(
            QRect(
                contentX,
                option.rect.top(),
                nameWidth,
                option.rect.height()
            ),
            Qt::AlignLeft | Qt::AlignVCenter,
            name
        );
        int titleIconX = contentX + metrics.horizontalAdvance(name) + iconTextGap;
        for (const QIcon &icon : titleIcons) {
            if (icon.isNull() || titleIconX + iconSize > contentRight) {
                continue;
            }
            icon.paint(painter, QRect(
                titleIconX, option.rect.top() + (option.rect.height() - iconSize) / 2,
                iconSize, iconSize
            ));
            titleIconX += iconSize + iconTextGap;
        }

        int x = indicatorLeft;
        for (const Indicator &indicator : indicators) {
            int textX = x;
            if (!indicator.icon.isNull()) {
                indicator.icon.paint(
                    painter,
                    QRect(
                        x,
                        option.rect.top() + (option.rect.height() - iconSize) / 2,
                        iconSize,
                        iconSize
                    )
                );
                textX += iconSize + iconTextGap;
            }
            painter->setPen(indicator.color);
            painter->drawText(
                QRect(
                    textX,
                    option.rect.top(),
                    indicator.width - (textX - x),
                    option.rect.height()
                ),
                Qt::AlignLeft | Qt::AlignVCenter,
                indicator.text
            );
            x += indicator.width + gap;
        }
        painter->restore();
    }

    bool editorEvent(
        QEvent *event,
        QAbstractItemModel *,
        const QStyleOptionViewItem &option,
        const QModelIndex &index
    ) override {
        const int count = index.data(COMMENT_COUNT_ROLE).toInt();
        if (count <= 0
            || (event->type() != QEvent::MouseButtonPress
                && event->type() != QEvent::MouseButtonRelease)) {
            return false;
        }
        const auto *mouseEvent = static_cast<QMouseEvent *>(event);
        QStyleOptionViewItem styledOption(option);
        initStyleOption(&styledOption, index);
        const int width = Theme::metric("iconSmall") + 3
            + QFontMetrics(styledOption.font).horizontalAdvance(QString::number(count));
        if (mouseEvent->button() != Qt::LeftButton
            || mouseEvent->position().x() < option.rect.right() - width - 5) {
            return false;
        }
        if (event->type() == QEvent::MouseButtonPress) {
            indicatorPressed();
            return true;
        }
        openComments(index.data(Qt::UserRole).toInt());
        return true;
    }

protected:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override {
        QStyledItemDelegate::initStyleOption(option, index);
        const QVariant foreground = index.data(Qt::ForegroundRole);
        if (foreground.isValid()) {
            option->palette.setBrush(QPalette::HighlightedText, foreground.value<QBrush>());
        }
    }

private:
    QHash<int, QIcon> contextIcons;
    std::function<void(int)> openComments;
    std::function<void()> indicatorPressed;
};

static QString metadataName(const MetadataItem &item) {
    return item.displayName.value_or(item.name);
}

static void fillMetadataCombo(QComboBox *combo, const std::vector<MetadataItem> &items) {
    combo->clear();
    combo->addItem("—", QVariant());
    for (const MetadataItem &item : items) {
        combo->addItem(metadataName(item), item.id);
    }
}

static void selectMetadata(QComboBox *combo, const std::optional<int> id) {
    combo->setCurrentIndex(id.has_value() ? combo->findData(*id) : 0);
}

static std::optional<int> selectedMetadata(const QComboBox *combo) {
    return combo->currentData().isValid()
        ? std::optional<int>(combo->currentData().toInt())
        : std::nullopt;
}

static QJsonValue jsonValue(const std::optional<int> value) {
    return value.has_value()
        ? QJsonValue(*value)
        : QJsonValue(QJsonValue::Null);
}

class KnowledgeLevelRow final : public QAbstractButton {
public:
    using QAbstractButton::QAbstractButton;

protected:
    void paintEvent(QPaintEvent *) override {}
};

class KnowledgeLevelSlider final : public QSlider {
public:
    KnowledgeLevelSlider(
        QWidget *parent,
        QVBoxLayout &rows,
        const std::vector<KnowledgeLevel> &levels,
        const std::optional<int> selectedId
    ) : QSlider(Qt::Vertical, parent) {
        const auto selected = std::ranges::find(levels, selectedId.value_or(-1), &KnowledgeLevel::id);
        const int selectedIndex = selected == levels.end() ? -1 : static_cast<int>(selected - levels.begin());
        setRange(selectedIndex < 0 ? -1 : 0, static_cast<int>(levels.size()) - 1);
        setValue(selectedIndex);
        setVisible(!levels.empty());
        setInvertedAppearance(true);
        setInvertedControls(true);
        setPageStep(1);
        setFixedWidth(24);
        setMinimumHeight(0);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Ignored);
        setCursor(Qt::PointingHandCursor);
        setAccessibleName("Kenntnisstufe");

        handlePosition = selectedIndex;
        handleAnimation.setDuration(120);
        handleAnimation.setEasingCurve(QEasingCurve::OutCubic);
        connect(&handleAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant &position) {
            handlePosition = position.toReal();
            update();
        });
        connect(this, &QSlider::valueChanged, this, [this] {
            if (value() >= 0) {
                setMinimum(0);
            }
            animateHandle();
        });

        for (const auto &level : levels) {
            const int index = static_cast<int>(stops.size());
            auto *row = new KnowledgeLevelRow(parent);
            row->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
            row->setFocusPolicy(Qt::NoFocus);
            row->setCursor(Qt::PointingHandCursor);
            row->setAccessibleName(level.displayName);
            auto *rowLayout = new QVBoxLayout(row);
            const int padding = Theme::metric("spaceXs");
            rowLayout->setContentsMargins(0, padding, 0, padding);
            rowLayout->setSpacing(Theme::metric("spaceTight"));

            auto *heading = new QLabel(level.displayName, row);
            heading->setAttribute(Qt::WA_TransparentForMouseEvents);
            heading->setForegroundRole(QPalette::WindowText);
            QFont titleFont = heading->font();
            titleFont.setPixelSize(Theme::metric("fontBody"));
            titleFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
            heading->setFont(titleFont);
            rowLayout->addWidget(heading);

            auto *description = new QLabel(level.description, row);
            description->setAttribute(Qt::WA_TransparentForMouseEvents);
            description->setForegroundRole(QPalette::WindowText);
            description->setWordWrap(true);
            QFont descriptionFont = description->font();
            descriptionFont.setPixelSize(Theme::metric("fontCaption"));
            description->setFont(descriptionFont);
            QColor descriptionColor = Theme::color("textSecondary");
            descriptionColor.setAlphaF(0.8f);
            QPalette descriptionPalette = description->palette();
            descriptionPalette.setColor(QPalette::WindowText, descriptionColor);
            description->setPalette(descriptionPalette);
            rowLayout->addWidget(description);
            rows.addWidget(row);

            stops.push_back({level.id, heading});
            row->installEventFilter(this);
            heading->installEventFilter(this);
            connect(row, &QAbstractButton::clicked, this, [this, index] {
                setValue(index);
                setFocus(Qt::MouseFocusReason);
            });

            const QColor active = accent(maximum());
            const QColor neutral = Theme::color("textPrimary");
            const auto colorHeading = [heading](const QColor &color) {
                QPalette palette = heading->palette();
                palette.setColor(QPalette::WindowText, color);
                heading->setPalette(palette);
            };
            const QColor initialColor = index == value() ? active : neutral;
            colorHeading(initialColor);
            auto *transition = new QVariantAnimation(heading);
            transition->setDuration(120);
            transition->setEndValue(initialColor);
            connect(transition, &QVariantAnimation::valueChanged, heading, [colorHeading](const QVariant &color) {
                colorHeading(color.value<QColor>());
            });
            connect(this, &QSlider::valueChanged, heading, [=](const int selectedLevel) {
                const QColor target = selectedLevel == index ? active : neutral;
                if (transition->endValue().value<QColor>() != target) {
                    transition->stop();
                    transition->setStartValue(heading->palette().color(QPalette::WindowText));
                    transition->setEndValue(target);
                    transition->start();
                }
            });
        }
    }

    std::optional<int> selectedId() const {
        return value() < 0 ? std::nullopt : std::optional<int>(stops[value()].id);
    }

    void clearSelection() {
        setMinimum(-1);
        setValue(-1);
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::Move || event->type() == QEvent::Resize) {
            update();
        }
        return QSlider::eventFilter(watched, event);
    }

    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);

        const qreal x = width() / 2.0;
        const qreal top = stopY(0);
        const qreal bottom = stopY(maximum());
        if (top < bottom) {
            QLinearGradient gradient(0, top, 0, bottom);
            for (int index = 0; index <= maximum(); ++index) {
                gradient.setColorAt((stopY(index) - top) / (bottom - top), accent(index));
            }
            painter.setBrush(gradient);
            painter.drawRoundedRect(QRectF(x - 2, top - 2, 4, bottom - top + 4), 2, 2);
        }

        for (int index = 0; index <= maximum(); ++index) {
            painter.setBrush(accent(index));
            painter.drawEllipse(QPointF(x, stopY(index)), 3.25, 3.25);
        }

        if (handlePosition >= 0) {
            const QPointF center(x, handleY());
            if (hasFocus()) {
                painter.setBrush(Qt::NoBrush);
                painter.setPen(Theme::color("borderFocus"));
                painter.drawEllipse(center, 9.5, 9.5);
            }
            painter.setBrush(accent(handlePosition));
            painter.setPen(QPen(Theme::color("textPrimary"), 1.5));
            painter.drawEllipse(center, 6.5, 6.5);
        }
    }

    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() != Qt::LeftButton) {
            event->ignore();
            return;
        }
        handleAnimation.stop();
        const qreal y = event->position().y();
        const bool onHandle = handlePosition >= 0 && std::abs(y - handleY()) <= 7;
        dragOffset = onHandle ? y - handleY() : 0;
        setSliderDown(true);
        dragTo(y);
    }

    void mouseMoveEvent(QMouseEvent *event) override {
        if (isSliderDown()) {
            dragTo(event->position().y());
        }
    }

    void mouseReleaseEvent(QMouseEvent *event) override {
        if (event->button() != Qt::LeftButton || !isSliderDown()) {
            event->ignore();
            return;
        }
        dragTo(event->position().y());
        setSliderDown(false);
        const int nearest = qRound(handlePosition);
        if (nearest == value()) {
            animateHandle();
        } else {
            setValue(nearest);
        }
    }

private:
    struct Stop {
        int id;
        QLabel *heading;
    };

    QColor accent(const qreal position) const {
        const qreal intensity = position / std::max(1, maximum());
        const QColor gray(166, 166, 166);
        const QColor red(240, 82, 82);
        return QColor::fromRgbF(
            std::lerp(gray.redF(), red.redF(), intensity),
            std::lerp(gray.greenF(), red.greenF(), intensity),
            std::lerp(gray.blueF(), red.blueF(), intensity)
        );
    }

    qreal stopY(const int index) const {
        const QLabel *heading = stops[index].heading;
        return heading->mapTo(parentWidget(), QPointF(0, heading->height() / 2.0)).y() - y();
    }

    qreal handleY() const {
        const int index = static_cast<int>(handlePosition);
        return std::lerp(stopY(index), stopY(std::min(index + 1, maximum())), handlePosition - index);
    }

    void dragTo(const qreal pointerY) {
        const qreal y = pointerY - dragOffset;
        handlePosition = maximum();
        for (int index = 1; index <= maximum(); ++index) {
            const qreal bottom = stopY(index);
            if (y <= bottom) {
                const qreal top = stopY(index - 1);
                handlePosition = index - 1 + std::max(0.0, (y - top) / (bottom - top));
                break;
            }
        }
        update();
    }

    void animateHandle() {
        handleAnimation.stop();
        if (handlePosition < 0 || value() < 0) {
            handlePosition = value();
            update();
            return;
        }
        handleAnimation.setStartValue(handlePosition);
        handleAnimation.setEndValue(static_cast<qreal>(value()));
        handleAnimation.start();
    }

    std::vector<Stop> stops;
    QVariantAnimation handleAnimation;
    qreal handlePosition;
    qreal dragOffset = 0;
};

static KnowledgeLevelSlider *addKnowledgeLevelColumn(
    QDialog &dialog,
    QHBoxLayout &columns,
    const QString &title,
    const std::vector<KnowledgeLevel> &levels,
    const std::optional<int> knowledgeLevelId
) {
    auto *column = new QVBoxLayout;
    column->addWidget(new QLabel(title, &dialog));

    auto *scrollArea = new QScrollArea(&dialog);
    scrollArea->setWidgetResizable(true);
    scrollArea->setSizeAdjustPolicy(QAbstractScrollArea::AdjustIgnored);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *selection = new QWidget(scrollArea);
    // Let the scroll area measure the wrapped rows at the viewport width.
    selection->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Ignored);
    auto *selectionLayout = new QHBoxLayout(selection);
    selectionLayout->setContentsMargins(0, 0, 0, 0);
    selectionLayout->setSpacing(Theme::metric("spaceSm"));
    auto *rows = new QVBoxLayout;
    rows->setSpacing(Theme::metric("spaceMd"));
    auto *slider = new KnowledgeLevelSlider(selection, *rows, levels, knowledgeLevelId);
    selectionLayout->addWidget(slider);
    selectionLayout->addLayout(rows, 1);
    rows->addStretch();
    scrollArea->setWidget(selection);
    column->addWidget(scrollArea, 1);

    auto *clearButton = new QPushButton("Kein Ziel", &dialog);
    clearButton->setAutoDefault(false);
    clearButton->setEnabled(slider->selectedId().has_value());
    column->addWidget(clearButton, 0, Qt::AlignLeft);
    QObject::connect(clearButton, &QPushButton::clicked, slider, &KnowledgeLevelSlider::clearSelection);
    QObject::connect(slider, &QSlider::valueChanged, clearButton, [clearButton](const int level) {
        clearButton->setEnabled(level >= 0);
    });
    columns.addLayout(column, 3);
    return slider;
}

static bool execNodeEditDialog(QDialog &dialog) {
    dialog.setMinimumHeight(420);
    dialog.resize(940, 760);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Save)->setText("Speichern");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    prepareFormDialog(dialog, *buttons, 760);
    return execDialog(dialog) == QDialog::Accepted;
}

static const MetadataItem *findMetadataItem(
    const std::vector<MetadataItem> &items,
    const std::optional<int> id
) {
    for (const MetadataItem &item : items) {
        if (id.has_value() && item.id == *id) {
            return &item;
        }
    }
    return nullptr;
}

static void setOptionalRole(
    QStandardItem *item,
    const int role,
    const std::optional<int> value
) {
    item->setData(value.has_value() ? QVariant(*value) : QVariant(), role);
}

static std::optional<int> optionalRole(const QModelIndex &index, const int role) {
    return index.data(role).isValid()
        ? std::optional<int>(index.data(role).toInt())
        : std::nullopt;
}

static void setDomainNodeRoles(QStandardItem *item, const DomainNode &node) {
    item->setData(node.name, NODE_NAME_ROLE);
    item->setData(node.flashcardCount, FLASHCARD_COUNT_ROLE);
    item->setData(node.taskCount, TASK_COUNT_ROLE);
    item->setData(QVariant::fromValue(node.pursuit), PURSUIT_ROLE);
    item->setData(static_cast<int>(node.comments.size()), COMMENT_COUNT_ROLE);
    setOptionalRole(item, CONTEXT_ID_ROLE, node.contextId);
    setOptionalRole(item, KNOWLEDGE_LEVEL_ROLE, node.knowledgeLevelId);
    setOptionalRole(item, COMPLETENESS_LEVEL_ROLE, node.completenessLevelId);
    setOptionalRole(item, FLASHCARD_STATUS_ROLE, node.flashcardStatusId);
    setOptionalRole(item, VERIFICATION_STATUS_ROLE, node.verificationStatusId);
    setOptionalRole(item, VERIFICATION_LEVEL_ROLE, node.verificationLevelId);
}

static void setNodeDocument(QStandardItem *item, const bool hasDocument) {
    item->setData(hasDocument, HAS_DOCUMENT_ROLE);
    item->setIcon(hasDocument ? Icons::get(Icons::QuillPen) : QIcon{});
}

static void refreshDomainNodeText(QStandardItem *item) {
    const QString name = item->data(NODE_NAME_ROLE).toString();
    item->setText(name);
    const int flashcardCount = item->data(FLASHCARD_COUNT_ROLE).toInt();
    const int taskCount = item->data(TASK_COUNT_ROLE).toInt();

    QStringList details;
    if (taskCount > 0) {
        details.append("Aufgaben: " + QString::number(taskCount));
    }
    if (flashcardCount > 0) {
        details.append("Flashcards: " + QString::number(flashcardCount));
    }
    item->setToolTip(
        details.isEmpty() ? name : name + "\n" + details.join("\n")
    );
}

static void showDomainNodeDialog(
    QWidget *parent,
    ApiClient &apiClient,
    const int nodeId,
    const Metadata &metadata,
    const QString &name,
    const std::optional<int> contextId,
    const bool hasDocument,
    const std::optional<int> knowledgeLevelId,
    const std::optional<int> completenessLevelId,
    const std::optional<int> flashcardStatusId,
    const std::optional<int> verificationStatusId,
    const std::optional<int> verificationLevelId
) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Domain Node bearbeiten");
    auto *layout = new QVBoxLayout(&dialog);
    auto *columns = new QHBoxLayout;
    auto *slider = addKnowledgeLevelColumn(
        dialog, *columns, "Kenntnisstufe", metadata.knowledgeLevels, knowledgeLevelId
    );
    auto *form = new QFormLayout();
    auto *nameEdit = new QLineEdit(name, &dialog);
    form->addRow("Name", nameEdit);
    auto *contextEdit = new QComboBox(&dialog);
    contextEdit->addItem("Ohne Kontext");
    for (const Context &context : apiClient.contexts()) {
        contextEdit->addItem(contextIcon(context.icon), context.title, context.id);
    }
    contextEdit->setCurrentIndex(contextId ? qMax(0, contextEdit->findData(*contextId)) : 0);
    const std::optional<int> initialContextId = selectedMetadata(contextEdit);
    form->addRow("Kontext", contextEdit);
    QComboBox *completenessCombo = nullptr;
    QComboBox *flashcardStatusCombo = nullptr;
    QComboBox *verificationStatusCombo = nullptr;
    QComboBox *verificationLevelCombo = nullptr;
    if (hasDocument) {
        completenessCombo = new QComboBox(&dialog);
        flashcardStatusCombo = new QComboBox(&dialog);
        verificationStatusCombo = new QComboBox(&dialog);
        verificationLevelCombo = new QComboBox(&dialog);
        fillMetadataCombo(
            completenessCombo,
            metadata.documentCompletenessLevels
        );
        fillMetadataCombo(
            flashcardStatusCombo,
            metadata.documentFlashcardStatuses
        );
        fillMetadataCombo(
            verificationStatusCombo,
            metadata.documentVerificationStatuses
        );
        fillMetadataCombo(
            verificationLevelCombo,
            metadata.documentVerificationLevels
        );
        selectMetadata(completenessCombo, completenessLevelId);
        selectMetadata(flashcardStatusCombo, flashcardStatusId);
        selectMetadata(verificationStatusCombo, verificationStatusId);
        selectMetadata(verificationLevelCombo, verificationLevelId);
        form->addRow("Vollständigkeit", completenessCombo);
        form->addRow("Lernkartenstatus", flashcardStatusCombo);
        form->addRow("Verifizierungsstatus", verificationStatusCombo);
        form->addRow("Verifizierungsniveau", verificationLevelCombo);
    }
    columns->addLayout(form, 2);
    layout->addLayout(columns, 1);

    if (!execNodeEditDialog(dialog)) {
        return;
    }

    const QString updatedName = nameEdit->text().trimmed();
    if (!updatedName.isEmpty() && updatedName != name) {
        apiClient.updateDomainNodeField(
            nodeId, DomainNodeField::Name, updatedName
        );
    }

    const std::optional<int> updatedContextId = selectedMetadata(contextEdit);
    if (updatedContextId != initialContextId) {
        apiClient.updateDomainNodeContext(nodeId, updatedContextId);
    }

    const std::optional<int> updatedKnowledgeLevelId = slider->selectedId();
    if (updatedKnowledgeLevelId != knowledgeLevelId) {
        apiClient.updateDomainNodeField(
            nodeId, DomainNodeField::KnowledgeLevelId, jsonValue(updatedKnowledgeLevelId)
        );
    }

    if (hasDocument) {
        const std::optional<int> updatedCompletenessLevelId =
            selectedMetadata(completenessCombo);
        if (updatedCompletenessLevelId != completenessLevelId) {
            apiClient.updateDomainNodeField(
                nodeId,
                DomainNodeField::CompletenessLevelId,
                jsonValue(updatedCompletenessLevelId)
            );
        }

        const std::optional<int> updatedFlashcardStatusId =
            selectedMetadata(flashcardStatusCombo);
        if (updatedFlashcardStatusId != flashcardStatusId) {
            apiClient.updateDomainNodeField(
                nodeId,
                DomainNodeField::FlashcardStatusId,
                jsonValue(updatedFlashcardStatusId)
            );
        }

        const std::optional<int> updatedVerificationStatusId =
            selectedMetadata(verificationStatusCombo);
        if (updatedVerificationStatusId != verificationStatusId) {
            apiClient.updateDomainNodeField(
                nodeId,
                DomainNodeField::VerificationStatusId,
                jsonValue(updatedVerificationStatusId)
            );
        }

        const std::optional<int> updatedVerificationLevelId =
            selectedMetadata(verificationLevelCombo);
        if (updatedVerificationLevelId != verificationLevelId) {
            apiClient.updateDomainNodeField(
                nodeId,
                DomainNodeField::VerificationLevelId,
                jsonValue(updatedVerificationLevelId)
            );
        }
    }
}

static bool showFlashcardDialog(
    QWidget *parent,
    ApiClient &apiClient,
    const QString &title,
    QString &front,
    QString &back
) {
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.resize(540, 340);

    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout();
    auto *frontEdit = new ContentEditor(apiClient, front, &dialog);
    auto *backEdit = new ContentEditor(apiClient, back, &dialog);
    form->addRow("Front", frontEdit);
    form->addRow("Back", backEdit);
    layout->addLayout(form);

    auto *buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
        &dialog
    );
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    buttons->button(QDialogButtonBox::Ok)->setText("Erstellen");
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    prepareFormDialog(dialog, *buttons);

    if (execDialog(dialog) != QDialog::Accepted) {
        return false;
    }

    front = frontEdit->toPlainText().trimmed();
    back = backEdit->toPlainText().trimmed();
    return !front.isEmpty() && !back.isEmpty();
}

static void showFlashcardEditDialog(
    QWidget *parent,
    ApiClient &apiClient,
    const int nodeId,
    const Flashcard &flashcard
) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Lernkarte bearbeiten");
    dialog.resize(540, 340);

    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout();
    auto *frontEdit = new ContentEditor(apiClient, flashcard.front, &dialog);
    auto *backEdit = new ContentEditor(apiClient, flashcard.back, &dialog);
    form->addRow("Front", frontEdit);
    form->addRow("Back", backEdit);
    layout->addLayout(form);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText("Fertig");
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    prepareFormDialog(dialog, *buttons);
    execDialog(dialog, true);

    const QString front = frontEdit->toPlainText().trimmed();
    if (!front.isEmpty() && front != flashcard.front) {
        apiClient.updateFlashcardField(
            nodeId,
            flashcard.id,
            FlashcardField::Front,
            front
        );
    }

    const QString back = backEdit->toPlainText().trimmed();
    if (!back.isEmpty() && back != flashcard.back) {
        apiClient.updateFlashcardField(
            nodeId,
            flashcard.id,
            FlashcardField::Back,
            back
        );
    }
}

static void showPursuitDialog(
    QWidget *parent,
    ApiClient &apiClient,
    const int nodeId,
    const PursuitGoals goals
) {
    const Metadata &metadata = apiClient.metadata();
    QDialog dialog(parent);
    dialog.setWindowTitle("Bestrebung bearbeiten");
    auto *layout = new QVBoxLayout(&dialog);
    auto *columns = new QHBoxLayout;
    auto *slider = addKnowledgeLevelColumn(
        dialog, *columns, "Angestrebte Kenntnisstufe", metadata.knowledgeLevels, goals.knowledgeLevelId
    );

    auto *statusForm = new QFormLayout;
    auto *completeness = new QComboBox(&dialog);
    auto *flashcards = new QComboBox(&dialog);
    auto *verificationStatus = new QComboBox(&dialog);
    auto *verificationLevel = new QComboBox(&dialog);
    fillMetadataCombo(completeness, metadata.documentCompletenessLevels);
    fillMetadataCombo(flashcards, metadata.documentFlashcardStatuses);
    fillMetadataCombo(verificationStatus, metadata.documentVerificationStatuses);
    fillMetadataCombo(verificationLevel, metadata.documentVerificationLevels);
    selectMetadata(completeness, goals.completenessLevelId);
    selectMetadata(flashcards, goals.flashcardStatusId);
    selectMetadata(verificationStatus, goals.verificationStatusId);
    selectMetadata(verificationLevel, goals.verificationLevelId);
    statusForm->addRow("Vollständigkeit", completeness);
    statusForm->addRow("Lernkartenstatus", flashcards);
    statusForm->addRow("Verifizierungsstatus", verificationStatus);
    statusForm->addRow("Verifizierungsniveau", verificationLevel);
    columns->addLayout(statusForm, 2);
    layout->addLayout(columns, 1);

    if (!execNodeEditDialog(dialog)) {
        return;
    }

    const PursuitGoals updated{
        .knowledgeLevelId = slider->selectedId(),
        .completenessLevelId = selectedMetadata(completeness),
        .flashcardStatusId = selectedMetadata(flashcards),
        .verificationStatusId = selectedMetadata(verificationStatus),
        .verificationLevelId = selectedMetadata(verificationLevel)
    };
    if (updated != goals) {
        apiClient.updatePursuit(nodeId, updated);
    }
}

DomainView::DomainView(ApiClient &client, QWidget *parent)
    : QWidget(parent), apiClient(client) {
    setObjectName("domainView");
    setStyleSheet(Theme::style(Theme::domainView));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *splitter = new WorkspaceSplitter(Qt::Horizontal, this);

    treeView = new QTreeView(splitter);
    treeView->setObjectName("domainTree");
    treeView->setHeaderHidden(true);
    treeView->setFrameShape(QFrame::NoFrame);
    treeView->setIndentation(16);
    treeView->setMinimumWidth(280);
    treeView->setMaximumWidth(600);
    treeView->setUniformRowHeights(true);
    treeView->setSelectionBehavior(QAbstractItemView::SelectRows);
    treeView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    treeView->setContextMenuPolicy(Qt::CustomContextMenu);

    model = new QStandardItemModel(treeView);
    treeView->setModel(model);
    auto *nodeDelegate = new DomainNodeDelegate(
        [this](const int nodeId) { showDomainNodeComments(nodeId); },
        [this] { commentIndicatorPressed = true; },
        treeView
    );
    treeView->setItemDelegate(nodeDelegate);
    nodeDelegate->setContexts(apiClient.contexts());
    connect(&apiClient, &ApiClient::contextsReceived, treeView,
            [this, nodeDelegate](const std::vector<Context> &contexts) {
                nodeDelegate->setContexts(contexts);
                treeView->viewport()->update();
            });

    editorWidget = new QWidget(splitter);
    editorWidget->setObjectName("documentEditorPanel");
    editorWidget->setStyleSheet(Theme::style(Theme::documentPanel));
    auto *editorLayout = new QVBoxLayout(editorWidget);
    editorLayout->setContentsMargins(0, 0, 0, 0);
    editorLayout->setSpacing(0);

    auto *toolbar = new QWidget(editorWidget);
    toolbar->setObjectName("documentToolbar");
    toolbar->setFixedHeight(Theme::metric("documentToolbarHeight"));
    auto *toolbarLayout = new QHBoxLayout(toolbar);
    const int toolbarInset = Theme::metric("spaceSm");
    toolbarLayout->setContentsMargins(toolbarInset, 0, toolbarInset, 0);
    toolbarLayout->setSpacing(Theme::metric("spaceXs"));
    const int buttonHeight = Theme::metric("documentToolbarButtonHeight");
    editModeButton = new QPushButton("Bearbeitungsmodus", toolbar);
    editModeButton->setObjectName("documentEditMode");
    editModeButton->setCheckable(true);
    editModeButton->setFixedHeight(buttonHeight);
    editModeButton->setStyleSheet(Theme::style(Theme::navigationSegments));

    auto *actionsButton = new QToolButton(toolbar);
    actionsButton->setIcon(Icons::get(Icons::Options));
    actionsButton->setIconSize(Theme::iconSize("iconStandard"));
    actionsButton->setAutoRaise(true);
    actionsButton->setFixedSize(buttonHeight, buttonHeight);
    actionsButton->setAccessibleName("Aufschrieb-Aktionen");
    actionsButton->setToolTip("Aufschrieb-Aktionen");
    connect(actionsButton, &QToolButton::clicked, this, [this, actionsButton] {
        if (const auto *item = findDomainNodeItem(currentNodeId)) {
            showDomainNodeContextMenu(item->index(), actionsButton->mapToGlobal(QPoint(0, actionsButton->height())));
        }
    });

    detailsButton = new QToolButton(toolbar);
    detailsButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    detailsButton->setIcon(Icons::get(Icons::Sidebar));
    detailsButton->setIconSize(Theme::iconSize("iconStandard"));
    detailsButton->setAutoRaise(true);
    detailsButton->setFixedSize(buttonHeight, buttonHeight);
    detailsButton->setCheckable(true);
    detailsButton->setAccessibleName("Details");
    detailsButton->setToolTip("Details einblenden");
    toolbarLayout->addWidget(editModeButton);
    toolbarLayout->addStretch();
    toolbarLayout->addWidget(actionsButton);
    toolbarLayout->addWidget(detailsButton);
    editorLayout->addWidget(toolbar);

    auto *documentSplitter = new WorkspaceSplitter(Qt::Horizontal, editorWidget);
    documentContent = new QStackedWidget(documentSplitter);
    documentEditor = new DocumentEditor(documentContent);
    documentEditor->setObjectName("documentEditor");
    emptyDocumentState = new EmptyState(
        Icons::get(Icons::File, Theme::color("textDisabled")),
        "Kein Aufschrieb vorhanden",
        "Für dieses Thema wurde noch kein Aufschrieb erstellt.",
        documentContent
    );
    auto *createDocumentButton = emptyDocumentState->addAction(
        Icons::get(Icons::Add, Theme::color("textOnAction")), "Aufschrieb erstellen"
    );
    documentContent->addWidget(documentEditor);
    documentContent->addWidget(emptyDocumentState);
    connect(createDocumentButton, &QPushButton::clicked, this, [this, createDocumentButton] {
        creatingDocumentNodeId = currentNodeId;
        createDocumentButton->setEnabled(false);
        apiClient.createDocument(currentNodeId);
    });
    autosaveTimer = new QTimer(this);
    autosaveTimer->setInterval(1000);
    autosaveTimer->setSingleShot(true);
    maximumAutosaveTimer = new QTimer(this);
    maximumAutosaveTimer->setInterval(5000);
    maximumAutosaveTimer->setSingleShot(true);
    connect(editModeButton, &QPushButton::toggled, documentEditor, &DocumentEditor::setEditing);

    documentMetadataWidget = new QWidget(editorWidget);
    documentMetadataWidget->setObjectName("documentMetadataBar");
    auto *documentMetadataLayout = new QHBoxLayout(documentMetadataWidget);
    documentMetadataLayout->setContentsMargins(Theme::metric("spaceSm"), Theme::metric("spaceXs"),
        Theme::metric("spaceSm"), Theme::metric("spaceXs"));
    documentMetadataLayout->setSpacing(Theme::metric("spaceMd"));
    documentStatus = new DocumentStatus(documentMetadataWidget);
    saveStatus = new SaveStatus(documentMetadataWidget);
    documentMetadataLayout->addWidget(documentStatus, 1);
    documentMetadataLayout->addWidget(saveStatus);
    documentMetadataWidget->setMinimumHeight(Theme::metric("documentStatusHeight"));

    editorLayout->addWidget(documentSplitter, 1);
    editorLayout->addWidget(documentMetadataWidget);
    editorWidget->hide();

    auto *sidebarWidget = new QWidget(documentSplitter);
    sidebarWidget->setObjectName("sidebarPanel");
    sidebarWidget->setMinimumWidth(Theme::metric("documentDetailsMinWidth"));
    sidebarWidget->setStyleSheet(Theme::style(Theme::domainSidebar));
    auto *sidebarLayout = new QVBoxLayout(sidebarWidget);
    sidebarLayout->setContentsMargins(0, 0, 0, 0);
    sidebarLayout->setSpacing(0);

    auto *sidebarScrollArea = new QScrollArea(sidebarWidget);
    sidebarScrollArea->setObjectName("sidebarScrollArea");
    sidebarScrollArea->setWidgetResizable(true);
    sidebarScrollArea->setFrameShape(QFrame::NoFrame);
    sidebarScrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sidebarScrollArea->viewport()->setStyleSheet(
        Theme::style(Theme::domainSidebarViewport)
    );
    auto *sidebarContent = new QWidget(sidebarScrollArea);
    sidebarContent->setObjectName("sidebarContent");
    auto *sidebarContentLayout = new QVBoxLayout(sidebarContent);
    sidebarContentLayout->setContentsMargins(0, 0, 0, 0);
    sidebarContentLayout->setSpacing(0);

    auto *sidebarList = new QWidget(sidebarContent);
    sidebarList->setObjectName("sidebarList");
    sidebarList->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto *sidebarListLayout = new QVBoxLayout(sidebarList);
    sidebarListLayout->setContentsMargins(0, 0, 0, 0);
    sidebarListLayout->setSpacing(0);

    const int sectionInset = Theme::metric("spaceSm");
    const int sectionPadding = Theme::metric("spaceXs");
    const QMargins sectionMargins(sectionInset, sectionPadding, sectionInset, sectionPadding);
    const int sectionSpacing = Theme::metric("spaceTight");

    auto *taskPanel = new QWidget(sidebarList);
    taskPanel->setObjectName("taskPanel");
    taskPanel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto *taskPanelLayout = new QVBoxLayout(taskPanel);
    taskPanelLayout->setContentsMargins(sectionMargins);
    taskPanelLayout->setSpacing(sectionSpacing);

    taskListView = new QListView(taskPanel);
    taskListView->setObjectName("taskList");
    taskListView->setFrameShape(QFrame::NoFrame);
    taskListView->setTextElideMode(Qt::ElideRight);
    taskListView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    taskListView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    taskListView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    taskListView->setContextMenuPolicy(Qt::CustomContextMenu);
    taskModel = new QStandardItemModel(taskListView);
    taskListView->setModel(taskModel);
    taskListView->setItemDelegate(new CommentIndicatorDelegate(
        [this](const int taskId) { showTaskComments(taskId); },
        {},
        taskListView
    ));
    taskPanelLayout->addWidget(taskListView);

    auto *flashcardPanel = new QWidget(sidebarList);
    flashcardPanel->setObjectName("flashcardsPanel");
    flashcardPanel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto *flashcardPanelLayout = new QVBoxLayout(flashcardPanel);
    flashcardPanelLayout->setContentsMargins(sectionMargins);
    flashcardPanelLayout->setSpacing(sectionSpacing);

    flashcardListView = new QListView(flashcardPanel);
    flashcardListView->setObjectName("flashcardList");
    flashcardListView->setFrameShape(QFrame::NoFrame);
    flashcardListView->setWordWrap(false);
    flashcardListView->setTextElideMode(Qt::ElideRight);
    flashcardListView->setSpacing(0);
    flashcardListView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    flashcardListView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    flashcardListView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    flashcardListView->setContextMenuPolicy(Qt::CustomContextMenu);
    flashcardModel = new QStandardItemModel(flashcardListView);
    flashcardListView->setModel(flashcardModel);
    flashcardListView->setItemDelegate(new CommentIndicatorDelegate(
        [this](const int flashcardId) { showFlashcardComments(flashcardId); },
        [this] { commentIndicatorPressed = true; },
        flashcardListView
    ));
    flashcardPanelLayout->addWidget(flashcardListView);

    auto *sourcePanel = new QWidget(sidebarList);
    sourcePanel->setObjectName("sourcesPanel");
    sourcePanel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto *sourcePanelLayout = new QVBoxLayout(sourcePanel);
    sourcePanelLayout->setContentsMargins(sectionMargins);
    sourcePanelLayout->setSpacing(sectionSpacing);

    sourceListView = new QListView(sourcePanel);
    sourceListView->setObjectName("nodeSourceList");
    sourceListView->setFrameShape(QFrame::NoFrame);
    sourceListView->setTextElideMode(Qt::ElideRight);
    sourceListView->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sourceListView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sourceListView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    sourceListView->setContextMenuPolicy(Qt::CustomContextMenu);
    sourceModel = new QStandardItemModel(sourceListView);
    sourceListView->setModel(sourceModel);
    sourcePanelLayout->addWidget(sourceListView);

    const auto addSection = [sidebarList, sidebarListLayout, sectionInset](
        const QString &title, QWidget *panel, const QStandardItemModel *model,
        QLabel *status = nullptr
    ) {
        auto *header = new QWidget(sidebarList);
        header->setObjectName("sidebarSectionHeader");
        header->setAttribute(Qt::WA_StyledBackground);
        header->setMinimumHeight(Theme::metric("documentSectionHeight"));
        header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        auto *headerLayout = new QHBoxLayout(header);
        headerLayout->setContentsMargins(sectionInset, 0, sectionInset, 0);
        headerLayout->setSpacing(Theme::metric("spaceXs"));

        auto *titleLabel = new QLabel(title, header);
        titleLabel->setObjectName("sidebarSectionTitle");
        headerLayout->addWidget(titleLabel, 1);
        if (status) {
            status->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            status->setWordWrap(true);
            headerLayout->addWidget(status);
        }
        auto *countLabel = new QLabel(header);
        countLabel->setObjectName("sidebarSectionCount");
        countLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        headerLayout->addWidget(countLabel);

        const auto updateSection = [model, countLabel, panel, status] {
            const int count = model->rowCount();
            countLabel->setNum(count);
            countLabel->setVisible(count > 0);
            panel->setVisible(count > 0);
            if (status) {
                status->setVisible(count > 0 && !status->text().isEmpty());
            }
        };
        sidebarListLayout->addWidget(header);
        sidebarListLayout->addWidget(panel);
        connect(model, &QAbstractItemModel::rowsInserted, header, updateSection);
        connect(model, &QAbstractItemModel::rowsRemoved, header, updateSection);
        connect(model, &QAbstractItemModel::modelReset, header, updateSection);
        updateSection();
    };

    flashcardSectionStatusLabel = new QLabel(sidebarList);
    flashcardSectionStatusLabel->setObjectName("flashcardSectionStatus");
    flashcardSectionStatusLabel->hide();
    addSection("Aufgaben", taskPanel, taskModel);
    addSection("Flashcards", flashcardPanel, flashcardModel, flashcardSectionStatusLabel);
    addSection("Quellen", sourcePanel, sourceModel);
    sidebarContentLayout->addWidget(sidebarList);
    sidebarContentLayout->addStretch();
    sidebarScrollArea->setWidget(sidebarContent);
    sidebarLayout->addWidget(sidebarScrollArea);
    documentSplitter->addWidget(documentContent);
    documentSplitter->addWidget(sidebarWidget);
    documentSplitter->setStretchFactor(0, 1);
    documentSplitter->setStretchFactor(1, 0);
    sidebarWidget->hide();
    documentMetadataWidget->hide();
    editModeButton->hide();
    connect(detailsButton, &QToolButton::toggled, this,
            [this, documentSplitter, sidebarWidget](const bool visible) {
                detailsButton->setToolTip(visible ? "Details ausblenden" : "Details einblenden");
                sidebarWidget->setVisible(visible);
                if (visible) {
                    const int available = documentSplitter->width() - documentSplitter->handleWidth();
                    const int defaultWidth = qMin(Theme::metric("documentDetailsWidth"), available / 2);
                    const int width = QSettings("Misa", "misa").value(
                        "document/detailsWidth", defaultWidth
                    ).toInt();
                    documentSplitter->setSizes({qMax(1, available - width), width});
                }
            });
    connect(documentSplitter, &QSplitter::splitterMoved, this, [documentSplitter] {
        QSettings("Misa", "misa").setValue("document/detailsWidth", documentSplitter->sizes()[1]);
    });

    splitter->addWidget(treeView);
    splitter->addWidget(editorWidget);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({380, 1000});
    layout->addWidget(splitter);

    connect(&apiClient, &ApiClient::domainTreeReceived, this,
            [this](const std::vector<MetadataItem> &domains,
                   const std::vector<DomainNode> &nodes) {
                renderDomainTree(domains, nodes);
            });
    connect(&apiClient, &ApiClient::domainUpdated, this,
            [this](const MetadataItem &domain) {
                QStandardItem *item = findDomainItem(domain.id);
                if (!item) {
                    return;
                }
                setDomainItemAppearance(item, domain);
            });
    connect(&apiClient, &ApiClient::domainNodeCreated, this,
            [this](const DomainNode &node) {
                QStandardItem *parentItem = node.parentId.has_value()
                    ? findDomainNodeItem(*node.parentId)
                    : findDomainItem(node.domainId);
                if (!parentItem) {
                    return;
                }
                auto *item = new QStandardItem();
                item->setData(node.id, Qt::UserRole);
                setNodeDocument(item, node.hasDocument);
                setDomainNodeRoles(item, node);
                parentItem->appendRow(item);
                refreshDomainNodeText(item);
            });
    connect(&apiClient, &ApiClient::domainNodeFieldUpdated, this,
            [this](const int nodeId, const DomainNodeField field,
                   const QJsonValue &value) {
                QStandardItem *item = findDomainNodeItem(nodeId);
                if (!item) {
                    return;
                }
                switch (field) {
                    case DomainNodeField::Name:
                        item->setData(value.toString(), NODE_NAME_ROLE);
                        refreshDomainNodeText(item);
                        break;
                    case DomainNodeField::KnowledgeLevelId:
                        item->setData(value.isNull() ? QVariant() : value.toInt(),
                                      KNOWLEDGE_LEVEL_ROLE);
                        treeView->update(item->index());
                        break;
                    case DomainNodeField::CompletenessLevelId:
                        item->setData(value.isNull() ? QVariant() : value.toInt(),
                                      COMPLETENESS_LEVEL_ROLE);
                        break;
                    case DomainNodeField::FlashcardStatusId:
                        item->setData(value.isNull() ? QVariant() : value.toInt(),
                                      FLASHCARD_STATUS_ROLE);
                        break;
                    case DomainNodeField::VerificationStatusId:
                        item->setData(value.isNull() ? QVariant() : value.toInt(),
                                      VERIFICATION_STATUS_ROLE);
                        break;
                    case DomainNodeField::VerificationLevelId:
                        item->setData(value.isNull() ? QVariant() : value.toInt(),
                                      VERIFICATION_LEVEL_ROLE);
                        break;
                }
                if (currentNodeId == nodeId) {
                    updateFlashcardStatus(optionalRole(item->index(), FLASHCARD_STATUS_ROLE));
                }
                if (currentDocumentNodeId == nodeId) {
                    updateDocumentStatus(
                        optionalRole(item->index(), COMPLETENESS_LEVEL_ROLE),
                        optionalRole(item->index(), VERIFICATION_STATUS_ROLE),
                        optionalRole(item->index(), VERIFICATION_LEVEL_ROLE)
                    );
                }
            });
    connect(&apiClient, &ApiClient::domainNodeContextUpdated, this,
            [this](const int nodeId, const std::optional<int> contextId) {
                if (QStandardItem *item = findDomainNodeItem(nodeId)) {
                    setOptionalRole(item, CONTEXT_ID_ROLE, contextId);
                    treeView->update(item->index());
                }
            });
    connect(&apiClient, &ApiClient::pursuitUpdated, this,
            [this](const int nodeId, const PursuitGoals &goals) {
                if (QStandardItem *item = findDomainNodeItem(nodeId)) {
                    item->setData(QVariant::fromValue(goals), PURSUIT_ROLE);
                    treeView->update(item->index());
                    updateDomainCounts();
                }
            });
    connect(&apiClient, &ApiClient::domainNodeDeleted, this,
            [this](const int nodeId) {
                QStandardItem *item = findDomainNodeItem(nodeId);
                if (!item) {
                    return;
                }
                QStandardItem *currentItem = currentNodeId == -1
                    ? nullptr
                    : findDomainNodeItem(currentNodeId);
                for (QStandardItem *ancestor = currentItem;
                     ancestor;
                     ancestor = ancestor->parent()) {
                    if (ancestor == item) {
                        requestDocumentChange(-1);
                        break;
                    }
                }

                item->parent()->removeRow(item->row());
                updateDomainCounts();
            });
    connect(&apiClient, &ApiClient::documentReceived, this,
            [this](const Document &document) {
                if (!documentLoadPending || document.domainNodeId != pendingDocumentNodeId) {
                    return;
                }

                QStandardItem *item = findDomainNodeItem(document.domainNodeId);
                setNodeDocument(item, true);
                showDocument(document, item);
            });
    connect(&apiClient, &ApiClient::documentLoadFailed, this,
            [this](const int nodeId) {
                if (!documentLoadPending || nodeId != pendingDocumentNodeId) {
                    return;
                }

                documentLoadPending = false;
                currentDocumentNodeId = -1;
                documentMetadataWidget->hide();
            });
    connect(&apiClient, &ApiClient::documentCreated, this,
            [this, createDocumentButton](const Document &document) {
                const bool createdHere = document.domainNodeId == creatingDocumentNodeId;
                if (createdHere) {
                    creatingDocumentNodeId = -1;
                    createDocumentButton->setEnabled(true);
                }

                QStandardItem *item = findDomainNodeItem(document.domainNodeId);
                if (!item) {
                    return;
                }
                setNodeDocument(item, true);
                updateDomainCounts();

                if (document.domainNodeId == currentNodeId && !documentChangePending) {
                    showDocument(document, item);
                }
            });
    connect(&apiClient, &ApiClient::documentCreationFailed, this,
            [this, createDocumentButton](const int nodeId) {
                if (nodeId == creatingDocumentNodeId) {
                    creatingDocumentNodeId = -1;
                    createDocumentButton->setEnabled(true);
                }
            });
    connect(&apiClient, &ApiClient::documentDeleted, this,
            [this](const int nodeId) {
                QStandardItem *item = findDomainNodeItem(nodeId);
                if (!item) {
                    return;
                }
                setNodeDocument(item, false);
                updateDomainCounts();
                if (currentNodeId == nodeId) {
                    requestDocumentChange(nodeId, false);
                }
            });
    connect(&apiClient, &ApiClient::documentUpdated, this,
            [this](const int nodeId, const bool successful) {
                if (!saveInProgress || nodeId != savingDocumentNodeId) {
                    return;
                }

                saveInProgress = false;
                savingDocumentNodeId = -1;
                if (!successful) {
                    saveStatus->setState(SaveStatus::Error);
                    documentChangePending = false;
                    closeContinuation = {};
                    if (QStandardItem *item = findDomainNodeItem(currentNodeId)) {
                        treeView->setCurrentIndex(item->index());
                    }
                    return;
                }

                savedContent = savingContent;
                saveStatus->setState(SaveStatus::Saved);
                if (documentChangePending || closeContinuation || !autosaveTimer->isActive()) {
                    finishPendingActions();
                }
            });
    connect(&apiClient, &ApiClient::documentVersionRestored, this,
            [this](const Document &document) {
                if (document.domainNodeId != currentDocumentNodeId) {
                    return;
                }

                autosaveTimer->stop();
                maximumAutosaveTimer->stop();
                savedContent = document.content;
                documentEditor->setMarkdown(document.content);
                saveStatus->setState(SaveStatus::Saved);
            });
    connect(treeView, &QTreeView::customContextMenuRequested, this,
            &DomainView::showDomainTreeContextMenu);
    connect(treeView, &QTreeView::clicked, this, [this](const QModelIndex &index) {
        if (commentIndicatorPressed) {
            commentIndicatorPressed = false;
            return;
        }
        const QModelIndex nodeIndex = index.sibling(index.row(), 0);
        if (!nodeIndex.data(Qt::UserRole).isValid()) {
            requestDocumentChange(-1);
            return;
        }

        if (nodeOpenHandler) {
            nodeOpenHandler(
                nodeIndex.data(Qt::UserRole).toInt(),
                nodeIndex.data(NODE_NAME_ROLE).toString()
            );
            return;
        }

        requestDocumentChange(
            nodeIndex.data(Qt::UserRole).toInt(),
            nodeIndex.data(HAS_DOCUMENT_ROLE).toBool()
        );
    });
    connect(flashcardListView, &QListView::clicked, this,
            [this](const QModelIndex &index) {
                if (commentIndicatorPressed) {
                    commentIndicatorPressed = false;
                    return;
                }
                editFlashcard(index.row());
            });
    connect(taskListView, &QListView::customContextMenuRequested, this,
            [this](const QPoint &position) {
                const QModelIndex index = taskListView->indexAt(position);
                if (!index.isValid()) {
                    return;
                }

                QMenu menu(taskListView);
                const int taskId = index.data(Qt::UserRole).toInt();
                const QString taskName = index.data().toString();
                QAction *editAction = menu.addAction(
                    Icons::get(Icons::Edit),
                    "Bearbeiten"
                );
                QAction *relationsAction = menu.addAction("Beziehungen verwalten");
                QAction *commentsAction = menu.addAction(
                    Icons::get(Icons::Comments),
                    "Kommentare anzeigen"
                );
                QAction *historyAction = menu.addAction(
                    Icons::get(Icons::VersionHistory),
                    "Versionshistorie"
                );
                menu.addSeparator();
                QAction *deleteAction = menu.addAction(Icons::get(Icons::Delete), "Löschen");
                QAction *selectedAction = menu.exec(
                    taskListView->viewport()->mapToGlobal(position)
                );
                if (selectedAction == editAction) {
                    editTask(taskId);
                } else if (selectedAction == relationsAction) {
                    if (const auto linkedTask = showTaskRelationsDialog(this, apiClient, taskId, taskName);
                        linkedTask && taskOpenHandler) {
                        taskOpenHandler(*linkedTask);
                    }
                } else if (selectedAction == commentsAction) {
                    showTaskComments(taskId);
                } else if (selectedAction == deleteAction) {
                    apiClient.deleteTask(taskId);
                } else if (selectedAction == historyAction) {
                    showVersionHistoryDialog(
                        taskListView,
                        apiClient,
                        taskId,
                        "Versionshistorie – " + taskName
                    );
                }
            });
    connect(flashcardListView, &QListView::customContextMenuRequested, this,
            [this](const QPoint &position) {
                const QModelIndex index = flashcardListView->indexAt(position);
                if (!index.isValid()) {
                    return;
                }

                QMenu menu(flashcardListView);
                QAction *commentsAction = menu.addAction(
                    Icons::get(Icons::Comments),
                    "Kommentare anzeigen"
                );
                QAction *historyAction = menu.addAction(
                    Icons::get(Icons::VersionHistory),
                    "Versionshistorie"
                );
                menu.addSeparator();
                QAction *deleteAction = menu.addAction(Icons::get(Icons::Delete), "Löschen");
                QAction *selectedAction = menu.exec(
                    flashcardListView->viewport()->mapToGlobal(position)
                );
                if (selectedAction == commentsAction) {
                    showFlashcardComments(index.data(Qt::UserRole).toInt());
                } else if (selectedAction == deleteAction) {
                    apiClient.deleteFlashcard(
                        currentNodeId,
                        index.data(Qt::UserRole).toInt()
                    );
                } else if (selectedAction == historyAction) {
                    showVersionHistoryDialog(
                        flashcardListView,
                        apiClient,
                        index.data(Qt::UserRole).toInt(),
                        "Versionshistorie – Lernkarte"
                    );
                }
            });
    connect(&apiClient, &ApiClient::nodeFlashcardsChanged, this,
            [this](const int nodeId) { apiClient.getNodeFlashcards(nodeId); });
    connect(&apiClient, &ApiClient::nodeFlashcardsReceived, this,
            [this](const int nodeId, const std::vector<Flashcard> &flashcards) {
                updateFlashcardCount(nodeId, static_cast<int>(flashcards.size()));
                if (nodeId != currentNodeId) {
                    return;
                }

                currentFlashcards = flashcards;
                flashcardModel->removeRows(0, flashcardModel->rowCount());
                for (const Flashcard &flashcard : flashcards) {
                    auto *item = new QStandardItem(flashcard.front);
                    item->setData(flashcard.id, Qt::UserRole);
                    item->setData(flashcard.back, FLASHCARD_BACK_ROLE);
                    item->setData(flashcard.id, COMMENT_ENTITY_ID_ROLE);
                    item->setData(
                        static_cast<int>(flashcard.comments.size()),
                        COMMENT_COUNT_ROLE
                    );
                    item->setIcon(Icons::get(Icons::Layers));
                    item->setSizeHint(QSize(0, Theme::metric("documentDetailRowHeight")));
                    flashcardModel->appendRow(item);
                }
                updateFlashcardView();
            });
    connect(sourceListView, &QListView::doubleClicked, this,
            [](const QModelIndex &index) {
                QDesktopServices::openUrl(index.data(SOURCE_URL_ROLE).toUrl());
            });
    connect(sourceListView, &QListView::customContextMenuRequested, this,
            [this](const QPoint &position) {
                const QModelIndex index = sourceListView->indexAt(position);
                if (!index.isValid()) {
                    return;
                }

                const int nodeId = currentNodeId;
                const QString sourceId = index.data(Qt::UserRole).toString();
                QMenu menu(sourceListView);
                QAction *unlinkAction = menu.addAction(
                    Icons::get(Icons::Delete),
                    "Verknüpfung entfernen"
                );
                if (menu.exec(sourceListView->viewport()->mapToGlobal(position)) == unlinkAction) {
                    apiClient.unlinkNodeSource(nodeId, sourceId);
                }
            });
    connect(&apiClient, &ApiClient::nodeSourcesReceived, this,
            [this](const int nodeId, const std::vector<Source> &sources) {
                if (nodeId == currentNodeId) {
                    renderSources(sources);
                }
            });
    connect(&apiClient, &ApiClient::sourcesChanged, this, [this] {
        if (currentNodeId != -1) {
            apiClient.getNodeSources(currentNodeId);
        }
    });
    connect(&apiClient, &ApiClient::taskReceived, this,
            [this](const std::vector<Task> &tasks) {
                currentTasks = tasks;
                tasksLoaded = true;
                updateDomainCounts();
                updateCurrentTaskCount();
                renderTasks();
            });
    connect(documentEditor, &DocumentEditor::markdownChanged, this, [this] {
        if (currentDocumentNodeId == -1) {
            return;
        }

        if (documentEditor->markdown() == savedContent) {
            autosaveTimer->stop();
            maximumAutosaveTimer->stop();
            saveStatus->setState(SaveStatus::Saved);
        } else {
            saveStatus->setState(SaveStatus::Saving);
            autosaveTimer->start();
            if (!maximumAutosaveTimer->isActive()) {
                maximumAutosaveTimer->start();
            }
        }
    });
    connect(autosaveTimer, &QTimer::timeout, this, &DomainView::startSave);
    connect(maximumAutosaveTimer, &QTimer::timeout, this, &DomainView::startSave);
}

void DomainView::saveBeforeClose(std::function<void()> continuation) {
    closeContinuation = std::move(continuation);
    autosaveTimer->stop();
    maximumAutosaveTimer->stop();
    finishPendingActions();
}

void DomainView::refreshTasks() {
    apiClient.getTasks();
}

void DomainView::setNodeOpenHandler(NodeOpenHandler handler) {
    nodeOpenHandler = std::move(handler);
    setProperty("navigationMode", true);
    treeView->setProperty("navigationMode", true);
    style()->unpolish(this);
    style()->polish(this);
    treeView->style()->unpolish(treeView);
    treeView->style()->polish(treeView);

    QFont treeFont(Theme::value("fontFamily"));
    treeFont.setPixelSize(Theme::metric("fontCaption"));
    treeView->setFont(treeFont);

    treeView->setMinimumWidth(0);
    treeView->setMaximumWidth(QWIDGETSIZE_MAX);
    treeView->setIndentation(18);
    treeView->setIconSize(Theme::iconSize("iconSmall"));
    treeView->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    treeView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    editorWidget->hide();
    const int inset = Theme::metric("spaceLg");
    layout()->setContentsMargins(inset, 0, inset, 0);
    setFocusProxy(treeView);
}

void DomainView::setBeforeNodeActionHandler(BeforeNodeActionHandler handler) {
    beforeNodeActionHandler = std::move(handler);
}

void DomainView::setTaskOpenHandler(std::function<void(int)> handler) {
    taskOpenHandler = std::move(handler);
}

void DomainView::showNode(const int nodeId, const DomainView *navigation) {
    nodeOnly = true;
    initialNodeId = nodeId;
    treeView->hide();
    if (navigation) {
        const auto copyChildren = [](const auto &copy, const QStandardItem *source,
                                     QStandardItem *target) -> void {
            for (int row = 0; row < source->rowCount(); ++row) {
                const auto *sourceItem = source->child(row);
                auto *item = sourceItem->clone();
                target->appendRow(item);
                copy(copy, sourceItem, item);
            }
        };
        domainNodes = navigation->domainNodes;
        copyChildren(copyChildren, navigation->model->invisibleRootItem(), model->invisibleRootItem());
        requestDocumentChange(nodeId, findDomainNodeItem(nodeId)->data(HAS_DOCUMENT_ROLE).toBool());
    } else {
        apiClient.getDomainTree();
    }
    apiClient.getTasks();
}

void DomainView::prepareNodeAction(
    const int nodeId,
    std::function<void()> continuation
) {
    if (beforeNodeActionHandler) {
        beforeNodeActionHandler(nodeId, std::move(continuation));
    } else {
        saveBeforeClose(std::move(continuation));
    }
}

void DomainView::requestDocumentChange(const int nodeId, const bool hasDocument) {
    const bool currentHasDocument = currentDocumentNodeId != -1 || documentLoadPending;
    if (nodeId == currentNodeId && hasDocument == currentHasDocument
        && !documentChangePending) {
        return;
    }

    pendingDocumentNodeId = nodeId;
    pendingNodeHasDocument = hasDocument;
    documentChangePending = true;
    autosaveTimer->stop();
    maximumAutosaveTimer->stop();
    finishPendingActions();
}

void DomainView::continueDocumentChange() {
    const int nodeId = pendingDocumentNodeId;
    const bool hasDocument = pendingNodeHasDocument;
    documentChangePending = false;
    currentNodeId = nodeId;
    currentDocumentNodeId = -1;
    savedContent.clear();
    documentLoadPending = nodeId != -1 && hasDocument;
    flashcardModel->removeRows(0, flashcardModel->rowCount());
    taskModel->removeRows(0, taskModel->rowCount());
    currentFlashcards.clear();
    renderTasks();
    editModeButton->setChecked(false);
    editModeButton->hide();
    detailsButton->setChecked(false);
    documentEditor->setMarkdown({});
    documentMetadataWidget->hide();
    documentContent->setCurrentWidget(
        nodeId != -1 && !hasDocument ? static_cast<QWidget *>(emptyDocumentState) : documentEditor
    );
    editorWidget->setVisible(nodeId != -1);
    updateFlashcardView();
    renderSources({});

    if (nodeId != -1) {
        if (hasDocument) {
            apiClient.getDocument(nodeId);
        }
        const QModelIndex index = findDomainNodeItem(nodeId)->index();
        updateFlashcardStatus(optionalRole(index, FLASHCARD_STATUS_ROLE));
        apiClient.getNodeFlashcards(nodeId);
        apiClient.getNodeSources(nodeId);
    } else {
        updateFlashcardStatus(std::nullopt);
    }
}

void DomainView::showDocument(const Document &document, QStandardItem *item) {
    documentLoadPending = false;
    treeView->setCurrentIndex(item->index());
    currentDocumentNodeId = document.domainNodeId;
    savedContent = document.content;
    documentEditor->setMarkdown(document.content);
    updateFlashcardStatus(document.flashcardStatusId);
    updateDocumentStatus(
        document.completenessLevelId,
        document.verificationStatusId,
        document.verificationLevelId
    );
    saveStatus->setState(SaveStatus::Saved);
    editModeButton->show();
    documentContent->setCurrentWidget(documentEditor);
    editorWidget->show();
}

void DomainView::startSave() {
    if (saveInProgress || currentDocumentNodeId == -1
        || documentEditor->markdown() == savedContent) {
        return;
    }

    autosaveTimer->stop();
    maximumAutosaveTimer->stop();
    saveInProgress = true;
    savingDocumentNodeId = currentDocumentNodeId;
    savingContent = documentEditor->markdown();
    saveStatus->setState(SaveStatus::Saving);
    apiClient.updateDocument(currentDocumentNodeId, savingContent);
}

void DomainView::finishPendingActions() {
    if (saveInProgress) {
        return;
    }

    if (currentDocumentNodeId != -1 && documentEditor->markdown() != savedContent) {
        startSave();
        return;
    }

    if (documentChangePending) {
        continueDocumentChange();
    }

    if (closeContinuation) {
        auto continuation = std::move(closeContinuation);
        closeContinuation = {};
        continuation();
    }
}

void DomainView::renderDomainTree(
    const std::vector<MetadataItem> &domains,
    const std::vector<DomainNode> &nodes
) {
    const bool navigationMode = property("navigationMode").toBool();
    QSet<int> expandedDomains;
    QSet<int> expandedNodes;
    if (navigationMode) {
        std::function<void(const QModelIndex &)> rememberExpanded;
        rememberExpanded = [&](const QModelIndex &parent) {
            for (int row = 0; row < model->rowCount(parent); ++row) {
                const QModelIndex index = model->index(row, 0, parent);
                if (treeView->isExpanded(index)) {
                    const QVariant domainId = index.data(DOMAIN_ID_ROLE);
                    if (domainId.isValid()) {
                        expandedDomains.insert(domainId.toInt());
                    } else {
                        expandedNodes.insert(index.data(Qt::UserRole).toInt());
                    }
                }
                rememberExpanded(index);
            }
        };
        rememberExpanded({});
    }

    domainNodes = nodes;
    model->clear();
    model->setColumnCount(1);

    QModelIndexList itemsToExpand;
    for (const MetadataItem &domain : domains) {
        auto *domainItem = new QStandardItem(domain.name);
        QFont font = treeView->font();
        font.setPixelSize(Theme::metric("fontBody"));
        if (!navigationMode) {
            font.setBold(true);
        }
        domainItem->setFont(font);
        domainItem->setData(domain.id, DOMAIN_ID_ROLE);
        setDomainItemAppearance(domainItem, domain);
        model->appendRow(domainItem);
        if (expandedDomains.contains(domain.id)) {
            itemsToExpand.append(domainItem->index());
        }

        std::function<void(std::optional<int>, QStandardItem *)> addNodes;
        addNodes = [&](const std::optional<int> parentId, QStandardItem *parentItem) {
            for (const DomainNode &node : nodes) {
                if (node.domainId != domain.id || node.parentId != parentId) {
                    continue;
                }

                auto *item = new QStandardItem();
                item->setData(node.id, Qt::UserRole);
                setNodeDocument(item, node.hasDocument);
                setDomainNodeRoles(item, node);
                parentItem->appendRow(item);
                refreshDomainNodeText(item);
                if (expandedNodes.contains(node.id)) {
                    itemsToExpand.append(item->index());
                }
                addNodes(node.id, item);
            }
        };

        addNodes(std::nullopt, domainItem);
    }

    updateDomainCounts();
    treeView->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    if (navigationMode) {
        for (const QModelIndex &index : itemsToExpand) {
            treeView->expand(index);
        }
    } else {
        treeView->collapseAll();
    }

    if (nodeOnly && initialNodeId != -1) {
        QStandardItem *item = findDomainNodeItem(initialNodeId);
        requestDocumentChange(
            item ? initialNodeId : -1,
            item && item->data(HAS_DOCUMENT_ROLE).toBool()
        );
    }
}

void DomainView::updateDomainCounts() {
    if (!property("navigationMode").toBool()) {
        return;
    }

    QHash<int, int> tasksByNode;
    if (tasksLoaded) {
        for (const Task &task : currentTasks) {
            if (task.domainNodeId) {
                ++tasksByNode[*task.domainNodeId];
            }
        }
    }

    for (int row = 0; row < model->rowCount(); ++row) {
        QStandardItem *domain = model->item(row);
        int taskCount = 0;
        int pursuitCount = 0;
        int documentCount = 0;
        const auto countChildren = [&](const auto &recurse, const QStandardItem *parent) -> void {
            for (int childRow = 0; childRow < parent->rowCount(); ++childRow) {
                QStandardItem *node = parent->child(childRow);
                taskCount += tasksLoaded
                    ? tasksByNode.value(node->data(Qt::UserRole).toInt())
                    : node->data(TASK_COUNT_ROLE).toInt();
                pursuitCount += hasPursuit(node->index());
                documentCount += node->data(HAS_DOCUMENT_ROLE).toBool();
                recurse(recurse, node);
            }
        };
        countChildren(countChildren, domain);
        domain->setData(taskCount, TASK_COUNT_ROLE);
        domain->setData(pursuitCount, DOMAIN_PURSUIT_COUNT_ROLE);
        domain->setData(documentCount, DOMAIN_DOCUMENT_COUNT_ROLE);
    }
}

void DomainView::showDomainTreeContextMenu(const QPoint &position) {
    QModelIndex index = treeView->indexAt(position);

    if (!index.isValid()) {
        return;
    }

    index = index.sibling(index.row(), 0);

    if (index.data(DOMAIN_ID_ROLE).isValid()) {
        QMenu menu(treeView);
        QAction *createAction = menu.addAction(
            Icons::get(Icons::Add),
            "Root-Knoten hinzufügen"
        );
        QAction *colorAction = menu.addAction(property("navigationMode").toBool()
            ? "Fachfarbe auswählen" : "Schriftfarbe auswählen");
        QAction *iconAction = menu.addAction("Icon auswählen");
        QAction *removeIconAction = index.data(DOMAIN_ICON_ROLE).isValid()
            ? menu.addAction("Icon entfernen")
            : nullptr;

        QAction *selectedAction = menu.exec(treeView->viewport()->mapToGlobal(position));
        const int domainId = index.data(DOMAIN_ID_ROLE).toInt();
        const std::optional<QString> color = index.data(DOMAIN_COLOR_ROLE).isValid()
            ? std::optional(index.data(DOMAIN_COLOR_ROLE).toString())
            : std::nullopt;
        const std::optional<QByteArray> icon = index.data(DOMAIN_ICON_ROLE).isValid()
            ? std::optional(index.data(DOMAIN_ICON_ROLE).toByteArray())
            : std::nullopt;

        if (selectedAction == createAction) {
            const auto input = showTextInputDialog(
                treeView,
                "Root-Knoten hinzufügen",
                "Name"
            );
            const QString name = input ? input->trimmed() : QString();

            if (!name.isEmpty()) {
                apiClient.createRootDomainNode(domainId, name);
            }
        } else if (selectedAction == colorAction) {
            const QColor selectedColor = QColorDialog::getColor(
                color ? QColor(*color) : treeView->palette().color(QPalette::Text),
                treeView,
                "Schriftfarbe auswählen"
            );
            if (selectedColor.isValid()) {
                apiClient.updateDomain(domainId, selectedColor.name(), icon);
            }
        } else if (selectedAction == iconAction) {
            const QString fileName = showOpenFileDialog(
                treeView,
                "Icon auswählen",
                {},
                "PNG-Bilder (*.png)"
            );
            if (!fileName.isEmpty()) {
                QFile file(fileName);
                if (file.open(QIODevice::ReadOnly)) {
                    apiClient.updateDomain(domainId, color, file.readAll());
                }
            }
        } else if (removeIconAction && selectedAction == removeIconAction) {
            apiClient.updateDomain(domainId, color, std::nullopt);
        }

        return;
    }

    showDomainNodeContextMenu(index, treeView->viewport()->mapToGlobal(position));
}

void DomainView::showDomainNodeContextMenu(const QModelIndex &index, const QPoint &globalPosition) {
    const int nodeId = index.data(Qt::UserRole).toInt();
    QMenu menu(this);
    QMenu *addMenu = menu.addMenu("Hinzufügen");
    QAction *createAction = addMenu->addAction(
        Icons::get(Icons::Node),
        "Unterknoten"
    );
    QAction *createTaskAction = addMenu->addAction(
        Icons::get(Icons::Checklist),
        "Aufgabe"
    );
    QAction *createFlashcardAction = addMenu->addAction(
        Icons::get(Icons::Layers),
        "Lernkarte"
    );
    QAction *addSourceAction = addMenu->addAction(
        Icons::get(Icons::Bookmark),
        "Quelle"
    );
    QAction *editAction = menu.addAction(
        Icons::get(Icons::Edit),
        "Bearbeiten"
    );
    QAction *pursuitAction = menu.addAction(
        Icons::get(Icons::Pursuit),
        "Bestrebung bearbeiten"
    );
    QAction *commentsAction = menu.addAction(
        Icons::get(Icons::Comments),
        "Kommentare anzeigen"
    );
    QAction *createDocumentAction = nullptr;
    QAction *deleteDocumentAction = nullptr;
    QAction *documentHistoryAction = nullptr;
    const bool hasDocument = index.data(HAS_DOCUMENT_ROLE).toBool();
    if (!hasDocument) {
        createDocumentAction = menu.addAction(
            Icons::get(Icons::Add),
            "Aufschrieb erstellen"
        );
    }
    menu.addSeparator();
    QAction *historyAction = menu.addAction(
        Icons::get(Icons::VersionHistory),
        "Versionshistorie"
    );
    if (hasDocument) {
        documentHistoryAction = menu.addAction(
            Icons::get(Icons::VersionHistory),
            "Aufschrieb-Versionshistorie"
        );
    }
    menu.addSeparator();
    if (hasDocument) {
        deleteDocumentAction = menu.addAction(Icons::get(Icons::Delete), "Aufschrieb löschen");
    }
    QAction *deleteAction = menu.addAction(Icons::get(Icons::Delete), "Löschen");
    QAction *selectedAction = menu.exec(globalPosition);
    if (!selectedAction) {
        return;
    }

    const auto *item = findDomainNodeItem(nodeId);
    if (!item) {
        return;
    }
    const QModelIndex currentIndex = item->index();

    if (selectedAction == createAction) {
        const auto input = showTextInputDialog(
            this,
            "Unterknoten hinzufügen",
            "Name"
        );
        const QString name = input ? input->trimmed() : QString();

        if (!name.isEmpty()) {
            apiClient.createDomainNode(nodeId, name);
        }
    } else if (selectedAction == editAction) {
        showDomainNodeDialog(
            this,
            apiClient,
            nodeId,
            apiClient.metadata(),
            currentIndex.data(NODE_NAME_ROLE).toString(),
            optionalRole(currentIndex, CONTEXT_ID_ROLE),
            currentIndex.data(HAS_DOCUMENT_ROLE).toBool(),
            optionalRole(currentIndex, KNOWLEDGE_LEVEL_ROLE),
            optionalRole(currentIndex, COMPLETENESS_LEVEL_ROLE),
            optionalRole(currentIndex, FLASHCARD_STATUS_ROLE),
            optionalRole(currentIndex, VERIFICATION_STATUS_ROLE),
            optionalRole(currentIndex, VERIFICATION_LEVEL_ROLE)
        );
    } else if (selectedAction == pursuitAction) {
        showPursuitDialog(this, apiClient, nodeId, currentIndex.data(PURSUIT_ROLE).value<PursuitGoals>());
    } else if (selectedAction == commentsAction) {
        showDomainNodeComments(nodeId);
    } else if (createDocumentAction && selectedAction == createDocumentAction) {
        apiClient.createDocument(nodeId);
    } else if (deleteDocumentAction && selectedAction == deleteDocumentAction
               && QMessageBox::question(
                   this,
                   "Aufschrieb löschen",
                   "Aufschrieb dieses Domain Nodes löschen?"
               ) == QMessageBox::Yes) {
        prepareNodeAction(
            nodeId,
            [client = &apiClient, nodeId] { client->deleteDocument(nodeId); }
        );
    } else if (documentHistoryAction && selectedAction == documentHistoryAction) {
        const QString title = "Aufschrieb-Versionshistorie – "
            + currentIndex.data(NODE_NAME_ROLE).toString();
        prepareNodeAction(nodeId, [view = QPointer<DomainView>(this), nodeId, title] {
            if (view) {
                showDocumentVersionHistoryDialog(view.data(), view->apiClient, nodeId, title);
            }
        });
    } else if (selectedAction == createTaskAction) {
        createTask(nodeId);
    } else if (selectedAction == createFlashcardAction) {
        createFlashcard(nodeId);
    } else if (selectedAction == addSourceAction) {
        addSource(nodeId);
    } else if (selectedAction == historyAction) {
        showVersionHistoryDialog(
            this,
            apiClient,
            nodeId,
            "Versionshistorie – " + currentIndex.data(NODE_NAME_ROLE).toString()
        );
    } else if (selectedAction == deleteAction
               && QMessageBox::question(
                   this,
                   "Bereich löschen",
                   "Bereich einschließlich aller Unterbereiche löschen?"
               ) == QMessageBox::Yes) {
        prepareNodeAction(
            nodeId,
            [client = &apiClient, nodeId] { client->deleteDomainNode(nodeId); }
        );
    }
}

void DomainView::createFlashcard(const int nodeId) {
    QString front;
    QString back;
    if (showFlashcardDialog(this, apiClient, "Lernkarte erstellen", front, back)) {
        apiClient.createFlashcard(nodeId, front, back);
    }
}

void DomainView::showDomainNodeComments(const int nodeId) {
    const auto node = std::find_if(
        domainNodes.begin(), domainNodes.end(),
        [nodeId](const DomainNode &item) { return item.id == nodeId; }
    );
    if (node == domainNodes.end()) {
        return;
    }
    showCommentsDialog(
        treeView,
        apiClient,
        node->id,
        "Kommentare – " + node->name,
        node->comments
    );
    if (QStandardItem *item = findDomainNodeItem(nodeId)) {
        item->setData(static_cast<int>(node->comments.size()), COMMENT_COUNT_ROLE);
    }
}

void DomainView::showTaskComments(const int taskId) {
    const auto existing = std::find_if(
        currentTasks.begin(), currentTasks.end(),
        [taskId](const Task &item) { return item.id == taskId; }
    );
    if (existing == currentTasks.end()) {
        return;
    }
    Task task = *existing;
    showCommentsDialog(
        taskListView,
        apiClient,
        task.id,
        "Kommentare – " + task.name,
        task.comments
    );
    apiClient.getTasks();
}

void DomainView::showFlashcardComments(const int flashcardId) {
    const auto flashcard = std::find_if(
        currentFlashcards.begin(), currentFlashcards.end(),
        [flashcardId](const Flashcard &item) { return item.id == flashcardId; }
    );
    if (flashcard == currentFlashcards.end()) {
        return;
    }
    showCommentsDialog(
        flashcardListView,
        apiClient,
        flashcard->id,
        "Kommentare – Lernkarte",
        flashcard->comments
    );
    for (int row = 0; row < flashcardModel->rowCount(); ++row) {
        QStandardItem *item = flashcardModel->item(row);
        if (item->data(Qt::UserRole).toInt() == flashcardId) {
            item->setData(
                static_cast<int>(flashcard->comments.size()),
                COMMENT_COUNT_ROLE
            );
            break;
        }
    }
}

void DomainView::addSource(const int nodeId) {
    class SourceSearchField final : public QLineEdit {
    public:
        using QLineEdit::QLineEdit;

    protected:
        void mousePressEvent(QMouseEvent *event) override {
            QLineEdit::mousePressEvent(event);
            if (event->button() == Qt::LeftButton) {
                completer()->setCompletionPrefix(text());
                completer()->complete();
            }
        }
    };

    QDialog dialog(this);
    dialog.setWindowTitle("Quelle hinzufügen");
    auto *layout = new QVBoxLayout(&dialog);
    auto *search = new SourceSearchField(&dialog);
    search->setPlaceholderText("Nach Titel suchen");
    layout->addWidget(search);

    auto *choices = new QStandardItemModel(&dialog);
    auto *completer = new QCompleter(choices, &dialog);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setFilterMode(Qt::MatchContains);
    completer->setMaxVisibleItems(6);
    search->setCompleter(completer);
    connect(completer, qOverload<const QModelIndex &>(&QCompleter::activated), &dialog,
            [this, &dialog, nodeId](const QModelIndex &index) {
                apiClient.linkNodeSource(nodeId, index.data(Qt::UserRole).toString());
                dialog.accept();
            });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(&apiClient, &ApiClient::sourcesReceived, &dialog,
            [choices, search](const std::vector<Source> &sources) {
                choices->clear();
                for (const Source &source : sources) {
                    auto *item = new QStandardItem(source.title);
                    item->setData(source.id, Qt::UserRole);
                    choices->appendRow(item);
                }
                search->setPlaceholderText(sources.empty()
                    ? "Keine Quellen vorhanden" : "Nach Titel suchen");
            });

    prepareFormDialog(dialog, *buttons, 540);
    search->setFocus();
    apiClient.getSources();
    execDialog(dialog);
}

void DomainView::renderSources(const std::vector<Source> &sources) {
    sourceModel->clear();
    for (const Source &source : sources) {
        auto *item = new QStandardItem(source.title);
        item->setData(source.id, Qt::UserRole);
        item->setData(source.targetUrl(), SOURCE_URL_ROLE);
        item->setToolTip(source.title);
        item->setSizeHint(QSize(0, Theme::metric("documentDetailRowHeight")));
        sourceModel->appendRow(item);
    }

    sourceListView->setFixedHeight(sourceModel->rowCount() * Theme::metric("documentDetailRowHeight"));
}

void DomainView::editFlashcard(const int row) {
    QStandardItem *frontItem = flashcardModel->item(row, 0);
    showFlashcardEditDialog(this, apiClient, currentNodeId, {
        .id = frontItem->data(Qt::UserRole).toInt(),
        .front = frontItem->text(),
        .back = frontItem->data(FLASHCARD_BACK_ROLE).toString()
    });
}

void DomainView::renderTasks() {
    taskModel->clear();

    for (const Task &task : currentTasks) {
        if (task.domainNodeId != currentNodeId) {
            continue;
        }

        auto *item = new QStandardItem(task.name);
        item->setData(task.id, Qt::UserRole);
        item->setData(task.id, COMMENT_ENTITY_ID_ROLE);
        item->setData(static_cast<int>(task.comments.size()), COMMENT_COUNT_ROLE);
        item->setIcon(Icons::get(Icons::Checklist));
        item->setSizeHint(QSize(0, Theme::metric("documentDetailRowHeight")));
        taskModel->appendRow(item);
    }

    const int count = taskModel->rowCount();
    taskListView->setFixedHeight(count * Theme::metric("documentDetailRowHeight"));
}

void DomainView::createTask(const int nodeId) {
    showTaskCreateDialog(this, apiClient, 0, nodeId);
}

void DomainView::editTask(const int taskId) {
    const auto task = std::find_if(
        currentTasks.begin(), currentTasks.end(),
        [taskId](const Task &item) { return item.id == taskId; }
    );
    if (task == currentTasks.end()) {
        return;
    }

    showTaskEditDialog(this, apiClient, *task);
}

void DomainView::updateCurrentTaskCount() {
    if (currentNodeId == -1) {
        return;
    }

    const int count = static_cast<int>(std::count_if(
        currentTasks.begin(),
        currentTasks.end(),
        [this](const Task &task) { return task.domainNodeId == currentNodeId; }
    ));
    QStandardItem *item = findDomainNodeItem(currentNodeId);
    item->setData(count, TASK_COUNT_ROLE);
    refreshDomainNodeText(item);
}

void DomainView::updateFlashcardCount(const int nodeId, const int count) {
    QStandardItem *item = findDomainNodeItem(nodeId);
    item->setData(count, FLASHCARD_COUNT_ROLE);
    refreshDomainNodeText(item);
}

void DomainView::updateFlashcardStatus(const std::optional<int> statusId) {
    const MetadataItem *status = findMetadataItem(
        apiClient.metadata().documentFlashcardStatuses, statusId
    );
    if (!status) {
        flashcardSectionStatusLabel->clear();
        flashcardSectionStatusLabel->hide();
        return;
    }

    QString color = Theme::value("statusIdle");
    if (status->name == "partially_completed") {
        color = Theme::value("warning");
    } else if (status->name == "completed") {
        color = Theme::value("success");
    }

    flashcardSectionStatusLabel->setText(metadataName(*status));
    flashcardSectionStatusLabel->setStyleSheet("color: " + color + ";");
    flashcardSectionStatusLabel->setVisible(flashcardModel->rowCount() > 0);
}

void DomainView::updateDocumentStatus(
    const std::optional<int> completenessId,
    const std::optional<int> verificationStatusId,
    const std::optional<int> verificationLevelId
) {
    const MetadataItem *completeness = findMetadataItem(
        apiClient.metadata().documentCompletenessLevels, completenessId
    );
    QList<DocumentStatus::Item> items;
    if (completeness) {
        if (completeness->name == "none") {
            items.append({"Noch nicht ausgearbeitet", Theme::color("statusIdle")});
        } else if (completeness->name == "partial") {
            items.append({"Teilweise vollständig", Theme::color("warning")});
        } else if (completeness->name == "substantial") {
            items.append({"Weitgehend vollständig", Theme::color("partialSuccess")});
        } else {
            items.append({"Vollständig", Theme::color("success")});
        }
    } else {
        items.append({"Vollständigkeit unbewertet", Theme::color("statusIdle")});
    }

    const MetadataItem *verificationStatus = findMetadataItem(
        apiClient.metadata().documentVerificationStatuses,
        verificationStatusId
    );
    if (verificationStatus) {
        if (verificationStatus->name == "unverified") {
            items.append({"Nicht verifiziert", Theme::color("statusIdle")});
        } else if (verificationStatus->name == "partially_verified") {
            items.append({"Teilweise verifiziert", Theme::color("warning")});
        } else {
            items.append({"Verifiziert", Theme::color("success")});
        }

        const MetadataItem *verificationLevel = findMetadataItem(
            apiClient.metadata().documentVerificationLevels,
            verificationLevelId
        );
        if (verificationLevel) {
            if (verificationLevel->name == "self_reviewed") {
                items.append({"Selbst überprüft", Theme::color("textSecondary")});
            } else if (verificationLevel->name == "cross_checked") {
                items.append({"Mit Quellen abgeglichen", Theme::color("info")});
            } else {
                items.append({"Validiert", Theme::color("success")});
            }
        }
    } else {
        items.append({"Verifizierung unbewertet", Theme::color("statusIdle")});
    }

    documentStatus->setItems(items);
    documentMetadataWidget->show();
}

void DomainView::updateFlashcardView() {
    const int count = flashcardModel->rowCount();
    flashcardListView->setFixedHeight(count * Theme::metric("documentDetailRowHeight"));
}

QStandardItem *DomainView::findDomainItem(const int domainId) {
    const QModelIndexList matches = model->match(
        model->index(0, 0),
        DOMAIN_ID_ROLE,
        domainId,
        1,
        Qt::MatchExactly
    );

    return matches.isEmpty() ? nullptr : model->itemFromIndex(matches.first());
}

QStandardItem *DomainView::findDomainNodeItem(const int nodeId) {
    const QModelIndexList matches = model->match(
        model->index(0, 0),
        Qt::UserRole,
        nodeId,
        1,
        Qt::MatchExactly | Qt::MatchRecursive
    );

    return matches.isEmpty() ? nullptr : model->itemFromIndex(matches.first());
}
