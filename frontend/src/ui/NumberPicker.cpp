#include "NumberPicker.h"
#include "Theme.h"

#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

class NumberEditor final : public QDoubleSpinBox {
public:
    NumberEditor(const int minimumDigits, QWidget *parent)
        : QDoubleSpinBox(parent), minimumDigits(minimumDigits) {}

    QLineEdit *editor() const { return lineEdit(); }

protected:
    QString textFromValue(const double value) const override {
        return QDoubleSpinBox::textFromValue(value).rightJustified(minimumDigits, locale().zeroDigit().at(0));
    }

private:
    int minimumDigits;
};

} // namespace

NumberPicker::NumberPicker(QWidget *parent, const int minimumDigits) : QWidget(parent) {
    setObjectName("numberPicker");
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(Theme::style(Theme::numberPicker));
    setMinimumHeight(Theme::metric("formFieldHeight"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto *editor = new NumberEditor(minimumDigits, this);
    input = editor;
    input->setDecimals(0);
    input->setButtonSymbols(QAbstractSpinBox::NoButtons);
    input->setFrame(false);
    input->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setFocusProxy(input);
    setFocusPolicy(Qt::StrongFocus);
    auto *textInput = editor->editor();
    textInput->setObjectName("numberPickerInput");
    const int padding = Theme::metric("spaceMd");
    textInput->setTextMargins(padding, 0, padding, 0);

    const int border = Theme::metric("borderWidth");
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(border, border, border, border);
    layout->setSpacing(0);
    layout->addWidget(input, 1);

    auto *arrows = new QVBoxLayout;
    arrows->setSpacing(0);
    layout->addLayout(arrows);
    const auto addArrow = [this, arrows](const QString &symbol, const QString &label, const bool down) {
        auto *button = new QToolButton(this);
        button->setText(symbol);
        button->setAccessibleName(label);
        button->setProperty("lowerStep", down);
        button->setAutoRepeat(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Ignored);
        button->setFixedWidth(Theme::metric("comboArrowWidth"));
        arrows->addWidget(button, 1);
        return button;
    };
    connect(addArrow("▴", "Erhöhen", false), &QToolButton::clicked, input, &QAbstractSpinBox::stepUp);
    connect(addArrow("▾", "Verringern", true), &QToolButton::clicked, input, &QAbstractSpinBox::stepDown);
    connect(input, &QDoubleSpinBox::valueChanged, this, &NumberPicker::inputChanged);
    connect(textInput, &QLineEdit::textChanged, this, &NumberPicker::inputChanged);
}

qint64 NumberPicker::value() const {
    return static_cast<qint64>(input->value());
}

void NumberPicker::setValue(const qint64 value) {
    input->setValue(static_cast<double>(value));
}

void NumberPicker::setRange(const qint64 minimum, const qint64 maximum) {
    input->setRange(static_cast<double>(minimum), static_cast<double>(maximum));
}

void NumberPicker::setSuffix(const QString &suffix) {
    input->setSuffix(suffix);
}

bool NumberPicker::hasAcceptableInput() const {
    return input->hasAcceptableInput();
}

void NumberPicker::selectAll() {
    input->selectAll();
}
