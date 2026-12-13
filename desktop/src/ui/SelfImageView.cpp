#include "SelfImageView.h"

#include "CommentUi.h"
#include "DialogUtils.h"
#include "ExpansionButton.h"
#include "FlowLayout.h"
#include "ListUi.h"
#include "Theme.h"
#include "VersionHistoryDialog.h"
#include "resources/Icons.h"
#include "../api/ApiClient.h"

#include <QAction>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {

using Kind = SelfImageView::EntryKind;
using EntryGroups = QHash<int, QList<QJsonObject>>;
constexpr int chipHeight = 30;
constexpr int chipSpacing = 6;

struct EntryLabels {
    QString kind;
    QString noun;
    QString create;
    QString primaryField;
};

const EntryLabels &labels(Kind kind) {
    static const EntryLabels principle{"principle", "Prinzip", "Prinzip erstellen", "name"};
    static const EntryLabels rule{"rule", "Regel", "Regel erstellen", "statement"};
    static const EntryLabels boundary{"boundary", "Grenze", "Grenze erstellen", "statement"};
    static const EntryLabels trait{"character_trait", "Charaktereigenschaft", "Charaktereigenschaft erstellen", "name"};
    static const EntryLabels strength{"strength", "Stärke", "Stärke erstellen", "content"};
    static const EntryLabels weakness{"weakness", "Schwäche", "Schwäche erstellen", "content"};
    static const EntryLabels lifeGoal{"life_goal", "Lebensziel", "Lebensziel erstellen", "content"};
    switch (kind) {
        case Kind::Principle: return principle;
        case Kind::Rule: return rule;
        case Kind::Boundary: return boundary;
        case Kind::CharacterTrait: return trait;
        case Kind::Strength: return strength;
        case Kind::Weakness: return weakness;
        case Kind::LifeGoal: return lifeGoal;
    }
    Q_UNREACHABLE();
}

QString displayName(const QJsonObject &entry, Kind kind) {
    return entry[labels(kind).primaryField].toString();
}

bool isArchived(const QJsonObject &entry) {
    return entry["archived"].toBool();
}

QString markedName(const QJsonObject &entry, Kind kind) {
    const auto name = displayName(entry, kind);
    return isArchived(entry) ? name + " (archiviert)" : name;
}

QLabel *textLabel(const QString &text, QWidget *parent, const char *style = "") {
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setMinimumWidth(1);
    label->setAttribute(Qt::WA_TransparentForMouseEvents);
    label->setStyleSheet(Theme::style(style));
    return label;
}

QLabel *sectionTitle(const QString &title, QWidget *parent, const char *color = "textPrimary") {
    auto *label = textLabel(title, parent);
    label->setStyleSheet(QStringLiteral("color: %1; font-size: %2px; font-weight: %3;")
        .arg(Theme::value(color), Theme::value("fontSection"), Theme::value("fontWeightEmphasis")));
    return label;
}

void addEmptySectionHint(QVBoxLayout &layout, QWidget *parent) {
    layout.addWidget(textLabel("Keine Einträge", parent, "color: ${textSecondary}; font-size: ${fontCaption}px;"));
}

EntryGroups groupEntries(const QJsonArray &entries, bool includeArchived) {
    EntryGroups groups;
    for (const auto &value : entries) {
        const auto entry = value.toObject();
        if (includeArchived || !isArchived(entry)) {
            groups[entry["principle_id"].toInt()].append(entry);
        }
    }
    return groups;
}

QString entryPath(int id) {
    return QStringLiteral("/%1").arg(id);
}

class EntryRow final : public QFrame {
public:
    explicit EntryRow(QWidget *parent) : QFrame(parent) {
        setObjectName("selfImageEntry");
        setAttribute(Qt::WA_StyledBackground);
        setAttribute(Qt::WA_Hover);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            event->accept();
            return;
        }
        QFrame::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent *event) override {
        const auto position = event->position().toPoint();
        if (event->button() == Qt::LeftButton && rect().contains(position)) {
            event->accept();
            emit customContextMenuRequested(position);
            return;
        }
        QFrame::mouseReleaseEvent(event);
    }

    void contextMenuEvent(QContextMenuEvent *event) override {
        event->accept();
        emit customContextMenuRequested(event->reason() == QContextMenuEvent::Keyboard ? rect().bottomLeft()
                                                                                        : event->pos());
    }

    void keyPressEvent(QKeyEvent *event) override {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Space) {
            event->accept();
            if (!event->isAutoRepeat()) emit customContextMenuRequested(rect().bottomLeft());
            return;
        }
        QFrame::keyPressEvent(event);
    }
};

class CardColumns final : public QLayout {
public:
    explicit CardColumns(int preferredWidth, bool equalHeights = false)
        : preferredWidth(preferredWidth), equalHeights(equalHeights) {
        setContentsMargins(0, 0, 0, 0);
        setSpacing(Theme::metric("spaceSm"));
    }

    ~CardColumns() override { qDeleteAll(items); }

    void addItem(QLayoutItem *item) override {
        items.append(item);
        invalidate();
    }

    int count() const override { return static_cast<int>(items.size()); }
    QLayoutItem *itemAt(int index) const override { return items.value(index); }
    QLayoutItem *takeAt(int index) override {
        if (index < 0 || index >= count()) return nullptr;
        auto *item = items.takeAt(index);
        invalidate();
        return item;
    }

    QSize minimumSize() const override {
        QSize minimum(0, 0);
        for (auto *item : items) minimum = minimum.expandedTo(item->minimumSize());
        return minimum;
    }

    QSize sizeHint() const override {
        const int width = count() > 1 ? 2 * preferredWidth + spacing() : preferredWidth;
        return {width, heightForWidth(width)};
    }

    Qt::Orientations expandingDirections() const override { return Qt::Horizontal; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return arrange(QRect(0, 0, width, 0), false); }
    void setGeometry(const QRect &bounds) override {
        QLayout::setGeometry(bounds);
        arrange(bounds, true);
    }

private:
    int arrange(const QRect &bounds, bool placeItems) const {
        if (items.isEmpty()) return 0;
        const int gap = spacing();
        const int width = qMax(1, bounds.width());
        const int columns = qBound(1, (width + gap) / (preferredWidth + gap), count());
        QList<int> bottoms(columns, 0);
        QList<QRect> positions;
        for (auto *item : items) {
            auto shortest = std::min_element(bottoms.begin(), bottoms.end());
            const int column = static_cast<int>(shortest - bottoms.begin());
            const int left = column * (width + gap) / columns;
            const int right = (column + 1) * (width + gap) / columns - gap;
            const int cardWidth = right - left;
            const int y = *shortest > 0 ? *shortest + gap : 0;
            const int height = item->hasHeightForWidth() ? item->heightForWidth(cardWidth) : item->sizeHint().height();
            const int cardHeight = qMax(height, item->minimumSize().height());
            *shortest = y + cardHeight;
            if (placeItems) positions.append(QRect(bounds.topLeft() + QPoint(left, y), QSize(cardWidth, cardHeight)));
        }

        const int height = *std::max_element(bottoms.cbegin(), bottoms.cend());
        for (int i = 0; i < positions.size(); ++i) {
            if (equalHeights && columns > 1) positions[i].setHeight(height);
            items[i]->setGeometry(positions[i]);
        }
        return height;
    }

    QList<QLayoutItem *> items;
    int preferredWidth;
    bool equalHeights;
};

QFrame *panel(QWidget *parent) {
    auto *frame = new QFrame(parent);
    frame->setObjectName("selfImagePanel");
    frame->setAttribute(Qt::WA_StyledBackground);
    return frame;
}

QFrame *divider(QWidget *parent) {
    auto *line = new QFrame(parent);
    line->setObjectName("selfImageDivider");
    line->setAttribute(Qt::WA_StyledBackground);
    line->setAttribute(Qt::WA_TransparentForMouseEvents);
    line->setFixedHeight(Theme::metric("borderWidth"));
    return line;
}

QLabel *marker(const QString &text, const char *color, QWidget *parent) {
    auto *label = textLabel(text, parent);
    label->setWordWrap(false);
    auto font = label->font();
    font.setWeight(Theme::fontWeight("fontWeightEmphasis"));
    label->setFont(font);
    label->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::value(color)));
    return label;
}

void addMarkedText(EntryRow &row, QLabel *prefix, const QString &text) {
    auto *line = new QHBoxLayout(&row);
    const int verticalPadding = Theme::metric("spaceTight");
    line->setContentsMargins(0, verticalPadding, 0, verticalPadding);
    line->setSpacing(Theme::metric("spaceXs"));
    line->addWidget(prefix, 0, Qt::AlignTop);
    line->addWidget(textLabel(text, &row, "font-size: ${fontBody}px;"), 1);
}

const char *traitStatusColor(const QString &status) {
    if (status == "aspired") return "pursuitTarget";
    if (status == "developing") return "statusInProgress";
    if (status == "established") return "statusCompleted";
    if (status == "diminishing") return "mediaWarning";
    if (status == "discarded") return "statusCancelled";
    return "statusIdle";
}

class EntryForm final : public QDialog {
public:
    EntryForm(Kind kind, const QJsonObject &entry, const QJsonArray &principles,
              const std::vector<MetadataItem> &traitStatuses, QWidget *parent)
        : QDialog(parent), kind(kind) {
        const bool creating = !entry.contains("entity_id");
        setWindowTitle(creating ? labels(kind).create : labels(kind).noun + " bearbeiten");
        auto *layout = new QVBoxLayout(this);
        auto *fields = new QFormLayout;
        layout->addLayout(fields);

        if (labels(kind).primaryField == "name") {
            nameEdit = new QLineEdit(entry["name"].toString(), this);
            fields->addRow("&Name", nameEdit);
            addText(*fields, entry, "description", "&Beschreibung", 96);
            if (kind == Kind::CharacterTrait) {
                status = new QComboBox(this);
                status->setPlaceholderText("Status auswählen");
                for (const auto &option : traitStatuses) {
                    status->addItem(option.displayName.value_or(option.name), option.name);
                }
                status->setCurrentIndex(status->findData(entry["status"].toString()));
                fields->addRow("&Status", status);
            }
        } else if (labels(kind).primaryField == "content") {
            addText(*fields, entry, "content", "&Text", 132);
        } else {
            addText(*fields, entry, "statement", "&Formulierung", 96);
            principle = new QComboBox(this);
            principle->addItem("Ohne Prinzip", 0);
            for (const auto &value : principles) {
                const auto option = value.toObject();
                principle->addItem(markedName(option, Kind::Principle), option["entity_id"].toInt());
            }
            principle->setCurrentIndex(qMax(0, principle->findData(entry["principle_id"].toInt())));
            fields->addRow("&Prinzip", principle);
            if (kind == Kind::Boundary) {
                addText(*fields, entry, "initial_response", "&Erste Überschreitung", 70);
                addText(*fields, entry, "repeated_response", "&Wiederholte Überschreitung", 70);
            }
        }

        message = textLabel({}, this, "color: ${textSecondary};");
        message->hide();
        layout->addWidget(message);
        buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        prepareFormDialog(*this, *buttons, 520);
        if (creating) buttons->button(QDialogButtonBox::Save)->setText("Erstellen");
    }

    QJsonObject values() const {
        QJsonObject result{{"kind", labels(kind).kind}};
        if (labels(kind).primaryField == "content") {
            result["kind"] = "text_entry";
            result["type"] = labels(kind).kind;
        }
        if (nameEdit) result["name"] = nameEdit->text().trimmed();
        if (status) result["status"] = status->currentData().toString();
        if (principle) {
            const int id = principle->currentData().toInt();
            result["principle_id"] = id ? QJsonValue(id) : QJsonValue(QJsonValue::Null);
        }
        for (auto editor = textEdits.cbegin(); editor != textEdits.cend(); ++editor) {
            result[editor.key()] = editor.value()->toPlainText().trimmed();
        }
        return result;
    }

    void showMessage(const QString &text) {
        message->setText(text);
        message->setVisible(!text.isEmpty());
    }

    QDialogButtonBox *buttons;

private:
    void addText(QFormLayout &layout, const QJsonObject &entry, const QString &key,
                 const QString &label, int height) {
        auto *editor = new QPlainTextEdit(entry[key].toString(), this);
        editor->setMinimumHeight(height);
        editor->setTabChangesFocus(true);
        layout.addRow(label, editor);
        textEdits.insert(key, editor);
    }

    Kind kind;
    QLabel *message;
    QLineEdit *nameEdit = nullptr;
    QComboBox *principle = nullptr;
    QComboBox *status = nullptr;
    QHash<QString, QPlainTextEdit *> textEdits;
};

class PrinciplesSection final : public QWidget {
public:
    using RowMenu = std::function<void(QWidget &, Kind, const QJsonObject &)>;

    PrinciplesSection(const QJsonObject &entries, bool includeArchived, QSet<int> &collapsed,
                      RowMenu attachMenu, QWidget *parent);

private:
    void addPrinciple(CardColumns &columns, const QJsonObject &entry,
                      const QList<QJsonObject> &rules, const QList<QJsonObject> &boundaries);
    void addGroups(QVBoxLayout &layout, const QList<QJsonObject> &rules, const QList<QJsonObject> &boundaries);
    void addEntries(QVBoxLayout &layout, Kind kind, const QList<QJsonObject> &entries);

    QSet<int> &collapsed;
    RowMenu attachMenu;
};

}

SelfImageView::SelfImageView(ApiClient &apiClient, QWidget *parent)
    : QWidget(parent), apiClient(apiClient) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    message = textLabel({}, this, "color: ${textSecondary};");
    message->setMargin(Theme::metric("spaceLg"));
    message->hide();
    layout->addWidget(message);
    scroll = new QScrollArea(this);
    scroll->setAccessibleName("Selbstbild");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(scroll, 1);
}

void SelfImageView::refresh() { load(); }

void SelfImageView::load(std::function<void()> afterLoad) {
    const auto request = ++listRequest;
    if (entries.isEmpty()) showMessage("Selbstbild wird geladen …");
    apiClient.requestSelfImage({}, "GET", {}, *this,
        [this, request, afterLoad = std::move(afterLoad)](bool ok, int, const QJsonDocument &response) {
            if (request != listRequest) return;
            if (!ok || !response.isObject()) {
                showMessage("Das Selbstbild konnte nicht geladen werden.");
                return;
            }
            showMessage({});
            if (entries != response.object()) {
                entries = response.object();
                render();
            }
            if (afterLoad) afterLoad();
        });
}

void SelfImageView::create(Kind kind) {
    load([this, kind] { openForm(kind); });
}

void SelfImageView::toggleArchived() {
    includeArchived = !includeArchived;
    if (!entries.isEmpty()) render();
    refresh();
}

void SelfImageView::render() {
    const int position = scroll->verticalScrollBar()->value();
    auto *content = new QWidget;
    content->setStyleSheet(Theme::style(Theme::selfImage));
    auto *layout = new QVBoxLayout(content);
    const int margin = Theme::metric("spaceLg");
    layout->setContentsMargins(margin, margin, margin, margin);
    layout->setSpacing(Theme::metric("spaceLg"));

    if (includeArchived) {
        layout->addWidget(textLabel("Archivierte Einträge werden angezeigt", content, "color: ${textSecondary};"));
    }
    auto *traits = new QWidget(content);
    auto *traitLayout = new QVBoxLayout(traits);
    traitLayout->setContentsMargins(0, 0, 0, 0);
    traitLayout->setSpacing(Theme::metric("spaceSm"));
    addTraits(*traitLayout);
    layout->addWidget(traits);

    auto *strengthsAndWeaknesses = new CardColumns(328, true);
    layout->addLayout(strengthsAndWeaknesses);
    strengthsAndWeaknesses->addWidget(createTextSection(Kind::Strength, "Stärken", content));
    strengthsAndWeaknesses->addWidget(createTextSection(Kind::Weakness, "Schwächen", content));
    layout->addWidget(createTextSection(Kind::LifeGoal, "Lebensziele", content));
    layout->addWidget(new PrinciplesSection(entries, includeArchived, collapsed,
        [this](QWidget &row, Kind kind, const QJsonObject &entry) { connectEntryMenu(row, kind, entry); }, content));
    layout->addStretch(1);

    if (auto *previous = scroll->takeWidget()) previous->deleteLater();
    scroll->setWidget(content);
    scroll->verticalScrollBar()->setValue(position);
}

void SelfImageView::addTraits(QVBoxLayout &layout) {
    auto *parent = layout.parentWidget();
    layout.addWidget(sectionTitle("Charaktereigenschaften", parent));
    const auto &statuses = apiClient.metadata().characterTraitStatuses;
    auto *flow = new FlowLayout;
    flow->setSpacing(chipSpacing);
    for (const auto &value : entries["character_traits"].toArray()) {
        const auto entry = value.toObject();
        if (!includeArchived && isArchived(entry)) continue;

        auto *chip = new EntryRow(parent);
        chip->setProperty("appearance", "chip");
        chip->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        chip->setFixedHeight(chipHeight);
        auto *heading = new QHBoxLayout(chip);
        const int horizontal = Theme::metric("spaceSm");
        heading->setContentsMargins(horizontal, 0, horizontal, 0);
        heading->setSpacing(chipSpacing);

        const auto fullName = markedName(entry, Kind::CharacterTrait);
        auto *name = new ElidedLabel(fullName, chip);
        name->setAttribute(Qt::WA_TransparentForMouseEvents);
        name->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        name->setMinimumWidth(1);
        auto nameFont = name->font();
        nameFont.setPixelSize(Theme::metric("fontBody"));
        nameFont.setWeight(Theme::fontWeight("fontWeightEmphasis"));
        name->setFont(nameFont);
        heading->addWidget(name, 1, Qt::AlignVCenter);

        const auto key = entry["status"].toString();
        const auto status = std::ranges::find(statuses, key, &MetadataItem::name);
        const auto statusName = status == statuses.end() ? key : status->displayName.value_or(status->name);
        const int dotSize = chipSpacing;
        auto *dot = new QFrame(chip);
        dot->setFixedSize(dotSize, dotSize);
        dot->setAttribute(Qt::WA_StyledBackground);
        dot->setAttribute(Qt::WA_TransparentForMouseEvents);
        dot->setStyleSheet(QStringLiteral("background: %1; border-radius: %2px;")
            .arg(Theme::value(traitStatusColor(key))).arg(dotSize / 2));
        heading->addWidget(dot, 0, Qt::AlignVCenter);
        auto *statusLabel = textLabel(statusName, chip, "color: ${textSecondary}; font-size: ${fontCaption}px;");
        statusLabel->setWordWrap(false);
        statusLabel->setMinimumWidth(0);
        statusLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        heading->addWidget(statusLabel, 0, Qt::AlignVCenter);
        flow->addWidget(chip);
        connectEntryMenu(*chip, Kind::CharacterTrait, entry);
        chip->setToolTip(QStringLiteral("<qt>%1</qt>").arg(fullName.toHtmlEscaped()));
        chip->setAccessibleDescription(statusName);
    }
    if (flow->count() > 0) {
        layout.addLayout(flow);
    } else {
        delete flow;
        addEmptySectionHint(layout, parent);
    }
}

QWidget *SelfImageView::createTextSection(Kind kind, const QString &title, QWidget *parent) {
    const bool numbered = kind == Kind::LifeGoal;
    QWidget *section = numbered ? new QWidget(parent) : panel(parent);
    const char *color = "textSecondary";
    if (kind == Kind::Strength) {
        section->setProperty("tone", "strength");
        color = "selfImageStrengthAccent";
    } else if (kind == Kind::Weakness) {
        section->setProperty("tone", "weakness");
        color = "selfImageWeaknessAccent";
    }
    auto *layout = new QVBoxLayout(section);
    const int padding = numbered ? 0 : Theme::metric("spaceSm");
    layout->setContentsMargins(padding, padding, padding, padding);
    layout->setSpacing(Theme::metric("spaceSm"));
    layout->setAlignment(Qt::AlignTop);
    layout->addWidget(sectionTitle(title, section, numbered ? "textPrimary" : color));
    QList<QJsonObject> matching;
    for (const auto &value : entries["text_entries"].toArray()) {
        const auto entry = value.toObject();
        if (entry["type"].toString() == labels(kind).kind && (includeArchived || !isArchived(entry))) {
            matching.append(entry);
        }
    }
    if (matching.isEmpty()) {
        addEmptySectionHint(*layout, section);
        return section;
    }
    auto *rows = new QVBoxLayout;
    rows->setSpacing(Theme::metric(numbered ? "spaceTight" : "spaceXs"));
    layout->addLayout(rows);
    const auto digits = QString::number(matching.size()).size();
    for (int i = 0; i < matching.size(); ++i) {
        const auto &entry = matching[i];
        auto *row = new EntryRow(section);
        row->setProperty("tone", section->property("tone"));
        auto *prefix = marker(numbered ? QString::number(i + 1) + "." : QStringLiteral("•"), color, row);
        if (numbered) {
            if (i > 0) rows->addWidget(divider(section));
            prefix->setFixedWidth(prefix->fontMetrics().horizontalAdvance(QString(digits, QChar('8')) + "."));
            prefix->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        }
        addMarkedText(*row, prefix, markedName(entry, kind));
        rows->addWidget(row);
        connectEntryMenu(*row, kind, entry);
    }
    return section;
}

PrinciplesSection::PrinciplesSection(const QJsonObject &entries, bool includeArchived, QSet<int> &collapsed,
                                     RowMenu attachMenu, QWidget *parent)
    : QWidget(parent), collapsed(collapsed), attachMenu(std::move(attachMenu)) {
    const auto principles = entries["principles"].toArray();
    const auto rules = groupEntries(entries["rules"].toArray(), includeArchived);
    const auto boundaries = groupEntries(entries["boundaries"].toArray(), includeArchived);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(Theme::metric("spaceSm"));
    layout->addWidget(sectionTitle("Prinzipien, Regeln und Grenzen", this));
    auto *columns = new CardColumns(330);
    layout->addLayout(columns);

    for (const auto &value : principles) {
        const auto entry = value.toObject();
        const int id = entry["entity_id"].toInt();
        const auto principleRules = rules.value(id);
        const auto principleBoundaries = boundaries.value(id);
        if (isArchived(entry) && !includeArchived && principleRules.isEmpty() && principleBoundaries.isEmpty()) continue;
        addPrinciple(*columns, entry, principleRules, principleBoundaries);
    }

    if (rules.contains(0) || boundaries.contains(0)) {
        auto *card = panel(this);
        auto *cardLayout = new QVBoxLayout(card);
        const int padding = Theme::metric("spaceSm");
        cardLayout->setContentsMargins(padding, padding, padding, padding);
        cardLayout->setSpacing(Theme::metric("spaceXs"));
        auto *title = textLabel("Ohne Prinzip", card, "font-size: ${fontTitle}px; font-weight: ${fontWeightEmphasis};");
        cardLayout->addWidget(title);
        cardLayout->addWidget(divider(card));
        addGroups(*cardLayout, rules.value(0), boundaries.value(0));
        columns->addWidget(card);
    }
    if (columns->count() == 0) {
        layout->removeItem(columns);
        delete columns;
        addEmptySectionHint(*layout, this);
    }
}

void PrinciplesSection::addPrinciple(CardColumns &columns, const QJsonObject &entry,
                                     const QList<QJsonObject> &rules, const QList<QJsonObject> &boundaries) {
    const int id = entry["entity_id"].toInt();
    auto *card = panel(this);
    auto *cardLayout = new QVBoxLayout(card);
    const int padding = Theme::metric("spaceSm");
    cardLayout->setContentsMargins(padding, padding, padding, padding);
    cardLayout->setSpacing(Theme::metric("spaceXs"));
    columns.addWidget(card);

    auto *header = new EntryRow(card);
    auto *headerLayout = new QHBoxLayout(header);
    const int vertical = Theme::metric("spaceTight");
    headerLayout->setContentsMargins(0, vertical, 0, vertical);
    headerLayout->setSpacing(Theme::metric("spaceXs"));
    auto *title = new QVBoxLayout;
    title->setSpacing(Theme::metric("spaceXs"));
    title->addWidget(textLabel(markedName(entry, Kind::Principle), header,
                              "font-size: ${fontTitle}px; font-weight: ${fontWeightEmphasis};"));
    const auto description = entry["description"].toString();
    auto *descriptionLabel = description.isEmpty() ? nullptr : textLabel(description, header,
        "color: ${textSecondary}; font-size: ${fontCaption}px;");
    if (descriptionLabel) title->addWidget(descriptionLabel);
    headerLayout->addLayout(title, 1);
    cardLayout->addWidget(header);
    attachMenu(*header, Kind::Principle, entry);
    const bool hasEntries = !rules.isEmpty() || !boundaries.isEmpty();
    if (!hasEntries && !descriptionLabel) return;

    auto *toggle = new ExpansionButton(displayName(entry, Kind::Principle), !collapsed.contains(id), header);
    headerLayout->addWidget(toggle, 0, Qt::AlignTop);
    QWidget *body = nullptr;
    if (hasEntries) {
        body = new QWidget(card);
        auto *bodyLayout = new QVBoxLayout(body);
        bodyLayout->setContentsMargins(0, 0, 0, 0);
        bodyLayout->setSpacing(Theme::metric("spaceXs"));
        bodyLayout->addWidget(divider(body));
        addGroups(*bodyLayout, rules, boundaries);
        cardLayout->addWidget(body);
    }
    const auto showDetails = [descriptionLabel, body](bool expanded) {
        if (descriptionLabel) descriptionLabel->setVisible(expanded);
        if (body) body->setVisible(expanded);
    };
    showDetails(toggle->isChecked());
    connect(toggle, &QToolButton::toggled, card, [this, showDetails, id](bool expanded) {
        if (expanded) collapsed.remove(id);
        else collapsed.insert(id);
        showDetails(expanded);
    });
}

void PrinciplesSection::addGroups(QVBoxLayout &layout, const QList<QJsonObject> &rules,
                                   const QList<QJsonObject> &boundaries) {
    addEntries(layout, Kind::Rule, rules);
    if (!rules.isEmpty() && !boundaries.isEmpty()) layout.addSpacing(Theme::metric("spaceXs"));
    addEntries(layout, Kind::Boundary, boundaries);
}

void PrinciplesSection::addEntries(QVBoxLayout &layout, Kind kind, const QList<QJsonObject> &items) {
    if (items.isEmpty()) return;
    auto *group = new QVBoxLayout;
    group->setSpacing(Theme::metric("spaceXs"));
    layout.addLayout(group);
    auto *parent = layout.parentWidget();
    auto *heading = textLabel(kind == Kind::Rule ? "Regeln" : "Grenzen", parent,
        "font-size: ${fontBody}px; font-weight: ${fontWeightEmphasis};");
    group->addWidget(heading);
    for (const auto &entry : items) {
        auto *row = new EntryRow(parent);
        if (kind == Kind::Rule) {
            addMarkedText(*row, marker("•", "textSecondary", row), markedName(entry, kind));
        } else {
            auto *rowLayout = new QVBoxLayout(row);
            const int indent = Theme::metric("spaceSm");
            const int verticalPadding = Theme::metric("spaceTight");
            rowLayout->setContentsMargins(0, verticalPadding, 0, verticalPadding);
            rowLayout->setSpacing(Theme::metric("spaceXs"));
            rowLayout->addWidget(textLabel(markedName(entry, kind), row,
                "font-size: ${fontBody}px; font-weight: ${fontWeightEmphasis};"));
            const auto addResponse = [row, rowLayout, &entry, indent](const QString &key, const QString &title) {
                const auto response = entry[key].toString();
                if (response.isEmpty()) return;
                auto *reaction = new QVBoxLayout;
                reaction->setContentsMargins(indent, 0, 0, 0);
                reaction->setSpacing(Theme::metric("spaceTight"));
                reaction->addWidget(textLabel(title, row,
                    "color: ${textSecondary}; font-size: ${fontCaption}px; font-weight: ${fontWeightEmphasis};"));
                reaction->addWidget(textLabel(response, row, "color: ${textSecondary}; font-size: ${fontCaption}px;"));
                rowLayout->addLayout(reaction);
            };
            addResponse("initial_response", "Erste Überschreitung");
            addResponse("repeated_response", "Wiederholte Überschreitung");
        }
        group->addWidget(row);
        attachMenu(*row, kind, entry);
    }
}

void SelfImageView::connectEntryMenu(QWidget &row, Kind kind, const QJsonObject &entry) {
    row.setAccessibleName(markedName(entry, kind));
    connect(&row, &QWidget::customContextMenuRequested, this, [this, &row, kind, entry](const QPoint &position) {
        openEntryMenu(kind, entry, row.mapToGlobal(position));
    });
}

void SelfImageView::openEntryMenu(Kind kind, const QJsonObject &entry, const QPoint &position) {
    const int id = entry["entity_id"].toInt();
    const bool archived = isArchived(entry);
    const auto title = labels(kind).primaryField == "name" ? displayName(entry, kind) : labels(kind).noun;
    QMenu menu(this);
    if (kind == Kind::Principle) {
        menu.addAction(Icons::get(Icons::Add), labels(Kind::Rule).create, this, [this, id] {
            openForm(Kind::Rule, {{"principle_id", id}});
        });
        menu.addAction(Icons::get(Icons::Add), labels(Kind::Boundary).create, this, [this, id] {
            openForm(Kind::Boundary, {{"principle_id", id}});
        });
        menu.addSeparator();
    }
    menu.addAction(Icons::get(Icons::Edit), "Bearbeiten", this, [this, kind, entry] { openForm(kind, entry); });
    if (kind == Kind::CharacterTrait) {
        const auto description = entry["description"].toString();
        if (!description.isEmpty()) {
            menu.addAction("Beschreibung anzeigen", this, [this, title, description] {
                QDialog dialog(this);
                dialog.setWindowTitle(title);
                auto *layout = new QVBoxLayout(&dialog);
                auto *text = new QPlainTextEdit(description, &dialog);
                text->setReadOnly(true);
                text->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
                auto font = text->font();
                font.setPixelSize(Theme::metric("fontDocumentReading"));
                text->setFont(font);
                layout->addWidget(text);
                auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
                connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
                layout->addWidget(buttons);
                prepareDialog(dialog);
                execDialog(dialog);
            });
        }
        auto *statusMenu = menu.addMenu("Status ändern");
        for (const auto &status : apiClient.metadata().characterTraitStatuses) {
            auto *action = statusMenu->addAction(status.displayName.value_or(status.name), this, [this, id, key = status.name] {
                changeTraitStatus(id, key);
            });
            action->setCheckable(true);
            const bool current = status.name == entry["status"].toString();
            action->setChecked(current);
            action->setEnabled(!current);
        }
    }
    menu.addAction(Icons::get(Icons::Comments), "Kommentare", this, [this, id, title] {
        apiClient.getEntityComments(id, *this, [this, id, title](std::vector<Comment> comments) {
            showCommentsDialog(this, apiClient, id, "Kommentare – " + title, comments);
        });
    });
    const QString history = kind == Kind::CharacterTrait ? "Entwicklungsverlauf" : "Versionshistorie";
    menu.addAction(Icons::get(Icons::VersionHistory), history, this, [this, id, title, history] {
        showVersionHistoryDialog(this, apiClient, id, history + " – " + title);
    });
    menu.addSeparator();
    menu.addAction(archived ? "Wiederherstellen" : "Archivieren", this, [this, id, archived] {
        changeArchive(id, !archived);
    });
    menu.addAction(Icons::get(Icons::Delete), "Löschen", this, [this, kind, id] { remove(kind, id); });
    menu.exec(position);
}

void SelfImageView::openForm(Kind kind, const QJsonObject &entry) {
    const int id = entry["entity_id"].toInt();
    EntryForm form(kind, entry, entries["principles"].toArray(), apiClient.metadata().characterTraitStatuses, this);
    connect(form.buttons, &QDialogButtonBox::accepted, &form, [this, &form, kind, id] {
        const auto values = form.values();
        if (displayName(values, kind).isEmpty()) {
            form.showMessage(labels(kind).primaryField == "name" ? "Bitte gib einen Namen ein."
                                                                 : "Bitte gib einen Text ein.");
            return;
        }
        if (kind == Kind::CharacterTrait && values["status"].toString().isEmpty()) {
            form.showMessage("Bitte wähle einen Status aus.");
            return;
        }
        form.showMessage({});
        form.buttons->setEnabled(false);
        apiClient.requestSelfImage(id ? entryPath(id) : QString{}, id ? "PUT" : "POST", values, *this,
            [this, dialog = QPointer(&form)](bool ok, int status, const QJsonDocument &) {
                if (ok) {
                    if (dialog) dialog->accept();
                    refresh();
                } else if (dialog) {
                    dialog->buttons->setEnabled(true);
                    dialog->showMessage(status == 409 ? "Das ausgewählte Prinzip ist nicht mehr verfügbar."
                                                      : "Der Eintrag konnte nicht gespeichert werden.");
                }
            });
    });
    execDialog(form);
}

void SelfImageView::remove(Kind kind, int id) {
    const auto title = labels(kind).noun + " löschen";
    const auto question = kind == Kind::Principle
        ? QStringLiteral("Möchtest du das Prinzip löschen? Zugeordnete Regeln und Grenzen bleiben ohne Prinzip erhalten.")
        : QStringLiteral("Möchtest du diesen Eintrag löschen?");
    if (QMessageBox::question(this, title, question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
        != QMessageBox::Yes) return;

    apiClient.requestSelfImage(entryPath(id), "DELETE", {}, *this, [this, id](bool ok, int status, const QJsonDocument &) {
        if (!ok) QMessageBox::warning(this, "Selbstbild", "Der Eintrag konnte nicht gelöscht werden.");
        if (ok || status == 404) {
            collapsed.remove(id);
            refresh();
        }
    });
}

void SelfImageView::changeArchive(int id, bool archived) {
    apiClient.requestSelfImage(entryPath(id) + "/archive", "PUT", {{"archived", archived}}, *this,
        [this](bool ok, int status, const QJsonDocument &) {
            if (!ok) QMessageBox::warning(this, "Selbstbild", "Der Archivstatus konnte nicht geändert werden.");
            if (ok || status == 404) refresh();
        });
}

void SelfImageView::changeTraitStatus(int id, const QString &status) {
    apiClient.requestSelfImage(entryPath(id) + "/status", "PUT", {{"status", status}}, *this,
        [this](bool ok, int statusCode, const QJsonDocument &) {
            if (!ok) QMessageBox::warning(this, "Selbstbild", "Der Status konnte nicht geändert werden.");
            if (ok || statusCode == 404) refresh();
        });
}

void SelfImageView::showMessage(const QString &text) {
    message->setText(text);
    message->setVisible(!text.isEmpty());
}
