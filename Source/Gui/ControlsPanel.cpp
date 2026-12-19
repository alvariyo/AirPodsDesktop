// SPDX-License-Identifier: GPL-3.0-or-later

#include "ControlsPanel.h"

#include <utility>

#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

#include "../Core/Settings.h"
#include "Theme.h"

namespace Gui {
namespace {

QLabel *Label(const QString &text, const char *role)
{
    auto *label = new QLabel{text};
    label->setProperty("role", role);
    label->setTextFormat(Qt::PlainText);
    return label;
}

QVBoxLayout *Card(QVBoxLayout *parent)
{
    auto *frame = new QFrame;
    frame->setProperty("role", "card");
    auto *layout = new QVBoxLayout{frame};
    layout->setContentsMargins(16, 12, 16, 12);
    layout->setSpacing(10);
    parent->addWidget(frame);
    return layout;
}

constexpr std::array<const char *, 4> kOptions{"conversation", "volume", "ear", "one"};

} // namespace

ControlsPanel::ControlsPanel(QWidget *parent, QString pipe, std::optional<uint64_t> fixedAddress)
    : QDialog{parent}, _fixedAddress{fixedAddress}, _client{std::move(pipe)}
{
    setObjectName("airPodsControls");
    setWindowTitle(tr("AirPods controls"));
    setMinimumWidth(500);
    auto *root = new QVBoxLayout{this};
    root->setContentsMargins(20, 18, 20, 18);
    root->setSpacing(12);
    _title = Label("AirPods", "title");
    _source = Label({}, "secondary");
    _source->setObjectName("source");
    root->addWidget(_title);
    root->addWidget(_source);

    auto *row = new QHBoxLayout;
    root->addLayout(row);
    const QStringList parts{tr("Left"), tr("Right"), tr("Case")};
    for (int i = 0; i < 3; ++i) {
        auto *column = new QVBoxLayout;
        row->addLayout(column, 1);
        auto *card = Card(column);
        auto &cell = _batteries[i];
        card->addWidget(Label(parts[i], "heading"));
        cell.level = Label({}, "level");
        cell.level->setObjectName(QString{"battery%1"}.arg(i));
        card->addWidget(cell.level);
        cell.bar = new QProgressBar;
        cell.bar->setRange(0, 100);
        cell.bar->setTextVisible(false);
        cell.bar->setFixedHeight(5);
        cell.bar->setAccessibleName(parts[i]);
        card->addWidget(cell.bar);
        cell.detail = Label({}, "secondary");
        card->addWidget(cell.detail);
    }

    _message = Label({}, "secondary");
    _message->setWordWrap(true);
    _message->setObjectName("notice");
    root->addWidget(_message);
    _advanced = new QWidget;
    auto *stack = new QVBoxLayout{_advanced};
    stack->setContentsMargins(0, 0, 0, 0);
    stack->setSpacing(10);
    root->addWidget(_advanced);
    auto *audio = Card(stack);
    audio->addWidget(Label(tr("Listening mode"), "heading"));
    auto *modes = new QHBoxLayout;
    audio->addLayout(modes);
    const QStringList names{
        tr("Off"), tr("Noise cancellation"), tr("Transparency"), tr("Adaptive")};
    for (int i = 0; i < 4; ++i) {
        auto *button = new QPushButton{names[i]};
        button->setObjectName(QString{"mode%1"}.arg(i + 1));
        button->setAutoDefault(false);
        button->setCheckable(true);
        modes->addWidget(button);
        _modes[i] = button;
        connect(button, &QPushButton::clicked, this, [this, i] { Send("mode", i + 1); });
    }
    const QStringList toggles{
        tr("Conversation awareness"), tr("Personalized volume"), tr("Automatic ear detection"),
        tr("Noise cancellation with one AirPod")};
    for (int i = 0; i < 4; ++i) {
        auto *box = new QCheckBox{toggles[i]};
        box->setObjectName(kOptions[i]);
        _options[i] = box;
        audio->addWidget(box);
        connect(box, &QCheckBox::clicked, this, [this, i](bool on) { Send(kOptions[i], on); });
    }

    auto *input = Card(stack);
    _micRow = input->parentWidget();
    input->addWidget(Label(tr("Microphone"), "heading"));
    auto *controls = new QHBoxLayout;
    _mic = new QComboBox;
    _mic->setObjectName("mic");
    _mic->setAccessibleName(tr("Microphone mode"));
    _side = new QComboBox;
    _side->setObjectName("side");
    _side->setAccessibleName(tr("Microphone side"));
    _side->addItems({tr("Automatic"), tr("Right"), tr("Left")});
    controls->addWidget(_side, 1);
    controls->addWidget(_mic, 2);
    input->addLayout(controls);
    _micStatus = Label({}, "secondary");
    _micStatus->setWordWrap(true);
    input->addWidget(_micStatus);
    connect(_side, &QComboBox::activated, this, [this](int i) { Send("side", i); });
    connect(_mic, &QComboBox::activated, this, [this](int i) {
        Send("mic", _mic->itemData(i).toInt());
    });

    auto *sensor = Card(stack);
    _pulseRow = sensor->parentWidget();
    auto *pulseRow = new QHBoxLayout;
    pulseRow->addWidget(Label(tr("Heart rate"), "heading"));
    _pulseValue = Label({}, "heading");
    _pulseValue->setObjectName("reading");
    pulseRow->addWidget(_pulseValue, 1, Qt::AlignCenter);
    _pulse = new QPushButton;
    _pulse->setObjectName("pulse");
    _pulse->setAutoDefault(false);
    pulseRow->addWidget(_pulse);
    sensor->addLayout(pulseRow);
    connect(_pulse, &QPushButton::clicked, this, [this] {
        Send("pulse", _pulse->property("start").toBool());
    });

    connect(&_client, &Core::ControlsClient::Changed, this, &ControlsPanel::Refresh);
    connect(
        &Theme::Manager::Instance(), &Theme::Manager::Changed, this, &ControlsPanel::UpdateTheme);
    UpdateTheme();
    Refresh();
}

void ControlsPanel::UpdateTheme()
{
    const auto &c = Theme::Manager::Instance().Colors();
    setStyleSheet(QStringLiteral(R"(
        QDialog#airPodsControls { background: %1; }
        QFrame[role="card"] { background: %2; border: 1px solid %3; border-radius: 16px; }
        QLabel { border: none; background: transparent; color: %4; }
        QLabel[role="title"] { font-size: 24px; font-weight: 600; }
        QLabel[role="level"] { font-size: 23px; font-weight: 600; }
        QLabel[role="heading"] { font-weight: 600; }
        QLabel[role="secondary"] { color: %5; font-size: 12px; }
        QProgressBar { background: %3; border: none; border-radius: 2px; }
        QProgressBar::chunk { background: %6; border-radius: 2px; }
        QPushButton { border-radius: 9px; padding: 7px 10px; }
        QPushButton:checked { background: %6; color: %7; border-color: %6; }
    )")
                      .arg(
                          c.windowBackground.name(), c.surface.name(), c.cardBorder.name(),
                          c.text.name(), c.textSecondary.name(), c.accent.name(),
                          c.accentText.name()));
}

uint64_t ControlsPanel::TargetAddress() const
{
    // An embedded preview should never initialize or migrate the main app's settings.
    return _fixedAddress ? *_fixedAddress : Core::Settings::GetCurrent().device_address;
}

void ControlsPanel::AddLocalControls(QWidget *audio, QWidget *companion)
{
    auto *stack = static_cast<QVBoxLayout *>(layout());
    stack->insertWidget(stack->indexOf(_message), audio);
    stack->insertWidget(stack->indexOf(_message), companion);
    _companion = companion;
    stack->addStretch();
    Refresh();
}

void ControlsPanel::SetBluetoothState(const std::optional<Core::AirPods::State> &state)
{
    _bluetooth = state;
    if (isVisible()) {
        _client.SetTarget(TargetAddress());
        Refresh();
    }
}

void ControlsPanel::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    _client.SetTarget(TargetAddress());
    Refresh();
}

void ControlsPanel::hideEvent(QHideEvent *event)
{
    QDialog::hideEvent(event);
    _client.SetTarget(0);
}

void ControlsPanel::Send(const QString &action, int value)
{
    _client.SetTarget(TargetAddress());
    _client.Send(action, value);
    Refresh();
}

void ControlsPanel::Refresh()
{
    const auto &s = _client.State();
    const bool ready = !s.isEmpty();
    const QString fallback = _bluetooth ? _bluetooth->displayName : QString{};
    const auto name = s.value("model").toString();
    _title->setText((!name.isEmpty()       ? name
                     : !fallback.isEmpty() ? fallback
                                           : QString{"AirPods"})
                        .left(44));
    _source->setText(
        ready        ? tr("Connected through WPods")
        : _bluetooth ? tr("Bluetooth · approximate battery")
                     : tr("Waiting for AirPods"));
    if (_companion)
        _companion->setVisible(!ready && !_client.OtherPair());
    _message->setVisible((!ready && (!_companion || _client.OtherPair())) || _client.Failed());
    _message->setText(
        _client.Failed() ? tr("Command failed. Check the connection and try again.")
        : _client.OtherPair()
            ? tr("WPods is using a different pair. Select the same AirPods in both apps.")
            : tr("For listening modes and sensors, connect the same pair in WPods with the "
                 "AirPodsDesktop companion."));
    _advanced->setVisible(ready);
    _advanced->setEnabled(!_client.Pending());
    const QStringList keys{"left", "right", "case"};
    for (int i = 0; i < 3; ++i) {
        auto &cell = _batteries[i];
        int level = s.value(keys[i]).toInt(-1);
        QString detail;
        if (!ready && _bluetooth) {
            const auto &pods = _bluetooth->pods;
            const auto &pod = i == 0 ? pods.left : pods.right;
            const auto &battery = i == 2 ? _bluetooth->caseBox.battery : pod.battery;
            if (battery.Available())
                level = static_cast<int>(battery.Value());
            if (i == 2 ? _bluetooth->caseBox.isCharging : pod.isCharging)
                detail = tr("Charging");
            else if (i != 2 && pod.isInEar)
                detail = tr("In ear");
            else if (i != 2 && pod.isInCase)
                detail = tr("In case");
        }
        else if (ready) {
            const auto ear = s.value(keys[i] + "Ear").toString();
            if (ear == "InEar")
                detail = tr("In ear");
            if (ear == "InCase")
                detail = tr("In case");
            if (ear == "OutOfEar")
                detail = tr("Out of ear");
            if (ear == "Disconnected")
                detail = tr("Disconnected");
            if (s.value(keys[i] + "Charging").toBool())
                detail = tr("Charging");
        }
        const bool valid = level >= 0 && level <= 100;
        cell.level->setText(valid ? QString{"%1%"}.arg(level) : QStringLiteral("—"));
        cell.bar->setValue(valid ? level : 0);
        cell.detail->setText(detail);
    }
    if (!ready)
        return;
    for (int i = 0; i < 4; ++i) {
        _modes[i]->setChecked(s.value("mode").toInt() == i + 1);
        _modes[i]->setEnabled(
            s.value("noise").toBool() && (i != 0 || s.value("off").toBool()) &&
            (i != 3 || s.value("adaptive").toBool()));
        const auto flag = s.value(kOptions[i]);
        _options[i]->setVisible(flag.isBool());
        _options[i]->setChecked(flag.toBool());
    }
    const auto pulse = s.value("pulse").toString();
    _pulseRow->setVisible(!pulse.isEmpty());
    const int bpm = s.value("bpm").toInt();
    const bool start = pulse != "Streaming" && pulse != "Starting";
    _pulse->setProperty("start", start);
    _pulse->setText(start ? tr("Start") : tr("Stop"));
    _pulseValue->setText(
        pulse == "Streaming" && bpm > 0 && bpm <= 255 ? tr("%1 bpm").arg(bpm)
        : pulse == "Starting"                         ? tr("Measuring…")
        : pulse == "NoReading" || pulse == "Failed"   ? tr("No reading")
                                                      : QStringLiteral("—"));
    const bool stereo = s.value("stereo").toBool();
    _micRow->setVisible(stereo || s.value("side").isDouble());
    _side->setVisible(s.value("side").isDouble());
    _side->setCurrentIndex(s.value("side").toInt(-1));
    _mic->setVisible(stereo);
    _micStatus->setVisible(stereo);
    const QStringList labels{tr("Standard"), tr("Voice isolation"), tr("Wide spectrum")};
    const auto modes = s.value("modes").toArray();
    if (_mic->property("available").toJsonArray() != modes) {
        _mic->setProperty("available", QVariant::fromValue(modes));
        _mic->clear();
        for (int i = 0; i < labels.size(); ++i) {
            if (modes.contains(i))
                _mic->addItem(labels[i], i);
        }
    }
    _mic->setCurrentIndex(_mic->findData(s.value("mic").toInt(-1)));
    const auto status = s.value("micStatus").toString();
    _micStatus->setText(
        status == "Live"      ? tr("A2DP microphone active")
        : status == "Problem" ? tr("Microphone unavailable")
                              : tr("Select the WPods A2DP microphone in your calling app."));
}

} // namespace Gui
