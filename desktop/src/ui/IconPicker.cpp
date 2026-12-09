#include "IconPicker.h"

#include "../api/ApiClient.h"
#include "DialogUtils.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>

namespace {
class IconPicker final : public QDialog {
public:
    IconPicker(ApiClient &apiClient, QWidget *parent, int currentId);

    std::optional<IconSelection> selection;

private:
    void loadPage();
    void loadNearEnd();
    void selectCurrent();

    ApiClient &apiClient;
    int currentId;
    QListWidget *grid;
    QLabel *notice;
    QPushButton *select;
    int nextPage = 0;
    bool loading = false;
};

IconPicker::IconPicker(ApiClient &apiClient, QWidget *parent, const int currentId)
    : QDialog(parent), apiClient(apiClient), currentId(currentId) {
    setWindowTitle("Icon auswählen");
    auto *layout = new QVBoxLayout(this);
    notice = new QLabel("Icons werden geladen …", this);
    notice->setAlignment(Qt::AlignCenter);
    layout->addWidget(notice, 1);

    grid = new QListWidget(this);
    grid->setAccessibleName("Icon-Bibliothek");
    grid->setViewMode(QListView::IconMode);
    grid->setMovement(QListView::Static);
    grid->setResizeMode(QListView::Adjust);
    grid->setUniformItemSizes(true);
    grid->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    grid->setVerticalScrollMode(QListView::ScrollPerPixel);
    grid->setGridSize(iconLibraryCell);
    grid->setIconSize(iconLibraryPreview);
    grid->hide();
    layout->addWidget(grid, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Cancel)->setText("Abbrechen");
    select = buttons->addButton("Auswählen", QDialogButtonBox::AcceptRole);
    select->setEnabled(false);
    auto *remove = buttons->addButton("Zuordnung entfernen", QDialogButtonBox::ActionRole);
    remove->setEnabled(currentId != 0);

    connect(buttons, &QDialogButtonBox::accepted, this, &IconPicker::selectCurrent);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(remove, &QPushButton::clicked, this, [this] {
        selection = IconSelection{0, {}};
        accept();
    });
    connect(grid, &QListWidget::itemActivated, this, [this] { selectCurrent(); });
    connect(grid, &QListWidget::currentItemChanged, this, [this](const QListWidgetItem *item) {
        select->setEnabled(item && !item->icon().isNull());
    });
    auto *scroll = grid->verticalScrollBar();
    connect(scroll, &QScrollBar::valueChanged, this, [this] { loadNearEnd(); });
    connect(scroll, &QScrollBar::rangeChanged, this, [this] { loadNearEnd(); });

    prepareFormDialog(*this, *buttons);
    resize(520, 460);
    loadPage();
}

void IconPicker::loadPage() {
    loading = true;
    apiClient.getMediaAssets(MediaAssetFilter::Icons, 0, nextPage, *this,
        [this](std::optional<MediaAssetPage> page) {
            if (!page) {
                notice->setText("Die Icons konnten nicht geladen werden.");
                loading = false;
                return;
            }
            nextPage = page->next;
            for (const MediaAsset &asset : page->assets) {
                auto *item = new QListWidgetItem(QIcon(asset.icon), asset.displayName(), grid);
                item->setData(Qt::UserRole, asset.id);
                item->setToolTip(asset.displayName());
                if (asset.id == currentId) grid->setCurrentItem(item);
            }
            loading = false;
            if (grid->count() == 0) {
                notice->setText("Keine Icons vorhanden.");
            } else {
                notice->hide();
                grid->show();
                QTimer::singleShot(0, this, &IconPicker::loadNearEnd);
            }
        });
}

void IconPicker::loadNearEnd() {
    const auto *scroll = grid->verticalScrollBar();
    if (!loading && nextPage && grid->isVisible()
        && scroll->maximum() - scroll->value() <= 2 * iconLibraryCell.height()) {
        loadPage();
    }
}

void IconPicker::selectCurrent() {
    const auto *item = grid->currentItem();
    if (!item || item->icon().isNull()) return;
    selection = IconSelection{item->data(Qt::UserRole).toInt(), item->icon()};
    accept();
}
}

std::optional<IconSelection> pickIcon(ApiClient &apiClient, QWidget *parent, const int currentId) {
    IconPicker dialog(apiClient, parent, currentId);
    execDialog(dialog);
    return dialog.selection;
}
