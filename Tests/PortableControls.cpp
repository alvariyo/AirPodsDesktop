// SPDX-License-Identifier: GPL-3.0-or-later
// User-mode controls for the bound pair. The OS mixer and WPods have independent availability.
#include <cstdint>
#include <memory>
#include <optional>

#include <QApplication>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>
#include <QTranslator>
#include <QVBoxLayout>

#include <Config.h>
#include "Source/Core/OS/Windows.h"
#include "Source/Gui/ControlsPanel.h"
#include "Source/Gui/Theme.h"
#include "PortableCompanion.h"
#include "WindowsOutput.h"

namespace {

uint64_t BoundAddress()
{
    uint64_t address = 0;
    DWORD size = sizeof(address);
    const auto key = QStringLiteral("Software\\%1\\%1").arg(Config::ProgramName).toStdWString();
    const auto result = RegGetValueW(
        HKEY_CURRENT_USER, key.c_str(), L"device_address", RRF_RT_REG_QWORD | RRF_SUBKEY_WOW6464KEY,
        nullptr, &address, &size);
    return result == ERROR_SUCCESS && size == sizeof(address) ? address : 0;
}

QVBoxLayout *Card(QWidget *parent, const QString &title)
{
    parent->setProperty("role", "card");
    auto *box = new QVBoxLayout{parent};
    box->setContentsMargins(16, 14, 16, 14);
    box->setSpacing(10);
    auto *header = new QLabel{title};
    header->setProperty("role", "heading");
    box->addWidget(header);
    return box;
}

class Mixer final : public QFrame
{
public:
    explicit Mixer(uint64_t address) : _address{address}
    {
        auto *box = Card(this, "Volumen de los AirPods en Windows");
        _outputs.setAccessibleName("Salida de los AirPods");
        box->addWidget(&_outputs);
        auto *row = new QHBoxLayout;
        _slider.setRange(0, 100);
        _slider.setTracking(false);
        _slider.setAccessibleName("Volumen de salida");
        _amount.setMinimumWidth(45);
        _mute.setMinimumWidth(118);
        row->addWidget(&_slider, 1);
        row->addWidget(&_amount);
        row->addWidget(&_mute);
        box->addLayout(row);
        _status.setWordWrap(true);
        _status.setTextFormat(Qt::PlainText);
        _status.setProperty("role", "secondary");
        box->addWidget(&_status);
        connect(&_outputs, &QComboBox::activated, this, [this](int) { Refresh(); });
        connect(&_slider, &QSlider::sliderMoved, this, [this](int v) {
            _amount.setText(QString::number(v) + "%");
        });
        connect(&_slider, &QSlider::valueChanged, this, [this](int value) { Apply(value, {}); });
        connect(&_mute, &QPushButton::clicked, this, [this] { Apply({}, !_muted); });
        connect(&_poll, &QTimer::timeout, this, [this] {
            if (!_slider.isSliderDown())
                Refresh();
        });
        Refresh();
        if (address)
            _poll.start(1200);
    }

    bool Available() const
    {
        return _slider.isEnabled() || _mute.isEnabled();
    }

private:
    uint64_t _address;
    QComboBox _outputs;
    QSlider _slider{Qt::Horizontal};
    QPushButton _mute;
    QLabel _amount;
    QLabel _status;
    QTimer _poll;
    bool _muted{};
    QString _error;

    void Apply(std::optional<int> volume, std::optional<bool> mute)
    {
        const auto id = _outputs.currentData().toString();
        _error =
            WindowsOutput::Change(_address, id, volume, mute)
                ? QString{}
                : QStringLiteral("Windows no confirmó el cambio. Se muestra el estado actual.");
        Refresh();
    }

    void Refresh()
    {
        const auto endpoints = WindowsOutput::List(_address);
        const QSignalBlocker blocker(&_slider);
        const auto selected = _outputs.currentData().toString();
        int match = -1;
        int preferred = 0;
        bool changed = endpoints.size() != _outputs.count();
        for (int i = 0; i < endpoints.size(); ++i) {
            const auto &item = endpoints[i];
            if (item.id == selected)
                match = i;
            if (item.preferred)
                preferred = i;
            if (_outputs.itemData(i).toString() != item.id || _outputs.itemText(i) != item.name)
                changed = true;
        }
        if (changed) {
            _outputs.clear();
            for (const auto &item : endpoints)
                _outputs.addItem(item.name, item.id);
        }
        _outputs.setVisible(!endpoints.isEmpty());
        _slider.setEnabled(!endpoints.isEmpty());
        _mute.setEnabled(!endpoints.isEmpty());
        if (endpoints.isEmpty()) {
            _slider.setValue(0);
            _amount.setText("—");
            _mute.setText("Silenciar");
            _status.setText(
                _address ? "Windows no tiene una salida activa para este par. Conecta los AirPods."
                         : "Vincula tus AirPods en AirPodsDesktop y vuelve a abrir el panel.");
            return;
        }
        const int chosen = match < 0 ? preferred : match;
        _outputs.setCurrentIndex(chosen);
        const auto &item = endpoints[chosen];
        _muted = item.muted;
        _slider.setValue(item.volume);
        _amount.setText(QString::number(item.volume) + "%");
        _mute.setText(_muted ? "Activar sonido" : "Silenciar");
        _status.setText(
            !_error.isEmpty() ? _error
            : _muted          ? "Sonido silenciado en Windows."
            : item.preferred  ? "Salida predeterminada de Windows."
                              : "Esta salida no es la predeterminada de Windows.");
    }
};

class Connection final : public QFrame
{
public:
    Connection(Portable::Companion &client, uint64_t address) : _client{client}, _address{address}
    {
        auto *box = Card(this, "Controles de los auriculares");
        _description.setWordWrap(true);
        _description.setTextFormat(Qt::PlainText);
        box->addWidget(&_description);
        _start.setText("Iniciar complemento de WPods");
        box->addWidget(&_start);
        connect(&_start, &QPushButton::clicked, this, [this] {
            _start.setEnabled(false);
            _error = _client.Start();
            Refresh();
            _start.setEnabled(true);
        });
        connect(&_poll, &QTimer::timeout, this, [this] {
            if (isVisible())
                Refresh();
        });
        Refresh();
        _poll.start(3000);
    }

private:
    Portable::Companion &_client;
    uint64_t _address;
    QLabel _description;
    QPushButton _start;
    QTimer _poll;
    QString _error;
    void Refresh()
    {
        const auto reason = _address ? _client.Availability()
                                     : QStringLiteral("Falta la vinculación con AirPodsDesktop.");
        _start.setVisible(reason.isEmpty());
        _description.setText(
            !reason.isEmpty() ? reason
            : !_error.isEmpty()
                ? _error
                : "Se abrirá una copia temporal del cliente. El panel no instala controladores.");
    }
};

} // namespace

int main(int argc, char **argv)
{
    QApplication app{argc, argv};
    app.setApplicationName("AirPodsDesktop Controles");
    app.setStyle("Fusion");
    app.setWindowIcon(QIcon{Config::QrcIconSvg});
    const bool smoke = app.arguments().contains("--smoke");
    const uint64_t address = smoke ? 0 : BoundAddress();
    Core::OS::Windows::Winrt::Initialize();
    qRegisterMetaType<Core::AirPods::State>("Core::AirPods::State");
    QTranslator spanish;
    if (!spanish.load(QLocale{"es_ES"}, "apd", "_", app.applicationDirPath() + "/translations"))
        return 2;
    app.installTranslator(&spanish);
    Gui::Theme::ApplyApplicationTypography(QLocale{"es_ES"});
    Gui::Theme::Manager::Instance().ApplyToApplication();

    Portable::Companion client;
    QScrollArea window;
    window.setWindowTitle("AirPodsDesktop · Controles en directo");
    window.setFrameShape(QFrame::NoFrame);
    window.resize(570, 600);
    window.setWidgetResizable(true);
    auto *live =
        new Gui::ControlsPanel{&window, QStringLiteral("AirPodsDesktop.WPods.v1"), address};
    live->setWindowFlags(Qt::Widget);
    auto *audio = new Mixer(address);
    auto *connection = new Connection(client, address);
    live->AddLocalControls(audio, connection);
    window.setWidget(live);
    std::unique_ptr<Core::AirPods::Manager> manager;
    if (address) {
        manager = std::make_unique<Core::AirPods::Manager>();
        QObject::connect(
            manager.get(), &Core::AirPods::Manager::StateUpdated, live,
            [live](const Core::AirPods::State &state) { live->SetBluetoothState(state); },
            Qt::QueuedConnection);
        QObject::connect(
            manager.get(), &Core::AirPods::Manager::Disconnected, live,
            [live] { live->SetBluetoothState(std::nullopt); }, Qt::QueuedConnection);
        manager->OnAutomaticEarDetectionChanged(false);
        manager->OnRssiMinChanged(-80);
        manager->OnBoundDeviceAddressChanged(address);
    }
    window.show();
    if (smoke) {
        // No real pairing or audio writes. Verify disabled states and stale data removal.
        if (!client.CheckBundle() || client.Availability().isEmpty())
            return 3;
        if (audio->Available() || !WindowsOutput::List(0).isEmpty() ||
            WindowsOutput::Change(0, "missing", 50, {}) ||
            WindowsOutput::Change(0, "missing", {}, true))
            return 4;
        Core::AirPods::State ble{};
        ble.displayName = "AirPods Pro 3";
        ble.pods.left.battery = 70;
        live->SetBluetoothState(ble);
        auto *left = live->findChild<QLabel *>("battery0");
        if (!left || left->text() != "70%" || live->findChild<QPushButton *>("mode4")->isVisible())
            return 6;
        live->SetBluetoothState(std::nullopt);
        if (left->text().contains("70"))
            return 7;
        QTimer::singleShot(300, &window, [&window] {
            const auto path = qEnvironmentVariable("APD_PREVIEW_IMAGE");
            QCoreApplication::exit(path.isEmpty() || window.grab().save(path) ? 0 : 5);
        });
    }
    const auto result = app.exec();
    client.Stop();
    return result;
}
