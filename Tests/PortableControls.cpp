// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone test panel. No installer, shared instance mutex, media commands or registry writes.
#include <cstdint>
#include <memory>
#include <optional>

#include <QApplication>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QTimer>
#include <QTranslator>
#include <QUuid>
#include <QVBoxLayout>

#include <Config.h>
#include "Source/Core/OS/Windows.h"
#include "Source/Gui/ControlsPanel.h"
#include "Source/Gui/Theme.h"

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

// Each run has an independent, user-only demo pipe. Nothing from this server goes to WPods.
class Demo final : public QObject
{
public:
    bool Start(uint64_t address)
    {
        _state["address"] = QString("%1").arg(qulonglong(address), 12, 16, QChar{'0'});
        _server.setSocketOptions(QLocalServer::UserAccessOption);
        connect(&_server, &QLocalServer::newConnection, this, [this] {
            while (auto *peer = _server.nextPendingConnection()) {
                connect(peer, &QLocalSocket::disconnected, peer, &QObject::deleteLater);
                connect(peer, &QLocalSocket::readyRead, this, [this, peer] {
                    while (peer->canReadLine()) {
                        const auto msg = QJsonDocument::fromJson(peer->readLine()).object();
                        const auto key = msg.value("action").toString();
                        const int value = msg.value("value").toInt();
                        if (key == "pulse") {
                            _state["pulse"] = value == 1 ? "Streaming" : "Off";
                            _state["bpm"] = value == 1 ? 82 : 0;
                        }
                        else if (key == "mode" || key == "mic" || key == "side") {
                            _state[key] = value;
                        }
                        else if (
                            key == "conversation" || key == "volume" || key == "ear" ||
                            key == "one")
                        {
                            _state[key] = value != 0;
                        }
                        peer->write(QJsonDocument{_state}.toJson(QJsonDocument::Compact) + '\n');
                    }
                });
            }
        });
        return _server.listen(QUuid::createUuid().toString(QUuid::Id128));
    }

    QString Name() const
    {
        return _server.serverName();
    }

private:
    QLocalServer _server;
    QJsonObject _state{
        {"ready", true},
        {"ok", true},
        {"token", QString(32, 'f')},
        {"model", "AirPods Pro 3"},
        {"left", 73},
        {"right", 87},
        {"case", 61},
        {"leftEar", "InEar"},
        {"rightEar", "InEar"},
        {"caseCharging", true},
        {"noise", true},
        {"adaptive", true},
        {"off", true},
        {"mode", 2},
        {"conversation", true},
        {"volume", false},
        {"ear", true},
        {"one", false},
        {"stereo", true},
        {"side", 0},
        {"mic", 1},
        {"micStatus", "Live"},
        {"modes", QJsonArray{0, 1, 2}},
        {"pulse", "Off"}};
};

void AddPage(QTabWidget &tabs, const QString &name, const QString &help, QWidget *panel)
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout{page};
    layout->setContentsMargins(12, 12, 12, 12);
    auto *note = new QLabel{help};
    note->setWordWrap(true);
    note->setTextFormat(Qt::PlainText);
    note->setMargin(8);
    layout->addWidget(note);
    if (panel) {
        auto *scroll = new QScrollArea;
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        panel->setWindowFlags(Qt::Widget);
        scroll->setWidget(panel);
        layout->addWidget(scroll);
    }
    else {
        layout->addStretch();
    }
    tabs.addTab(page, name);
}

} // namespace

int main(int argc, char **argv)
{
    QApplication app{argc, argv};
    app.setApplicationName("AirPodsDesktop Preview");
    app.setStyle("Fusion");
    app.setWindowIcon(QIcon{Config::QrcIconSvg});
    const bool smoke = app.arguments().contains("--smoke");
    const uint64_t address = smoke ? 0 : BoundAddress();
    constexpr uint64_t demoAddress = 0x2027;

    QTranslator spanish;
    if (!spanish.load(QLocale{"es_ES"}, "apd", "_", app.applicationDirPath() + "/translations"))
        return 2;
    app.installTranslator(&spanish);
    Gui::Theme::ApplyApplicationTypography(QLocale{"es_ES"});
    Gui::Theme::Manager::Instance().ApplyToApplication();

    Demo demo;
    if (!demo.Start(demoAddress))
        return 3;
    QTabWidget tabs;
    tabs.setWindowTitle("AirPodsDesktop · Prueba portátil");
    tabs.resize(568, 780);
    tabs.setStyleSheet("QTabBar::tab { padding: 10px 24px; }");
    std::unique_ptr<Core::AirPods::Manager> manager;
    Gui::ControlsPanel *sample = nullptr;
    if (smoke) {
        sample = new Gui::ControlsPanel{&tabs, QUuid::createUuid().toString(QUuid::Id128), 0};
        AddPage(tabs, "En directo", "Prueba sin dispositivo.", sample);
    }
    else if (address != 0) {
        Core::OS::Windows::Winrt::Initialize();
        qRegisterMetaType<Core::AirPods::State>("Core::AirPods::State");
        auto *live =
            new Gui::ControlsPanel{&tabs, QStringLiteral("AirPodsDesktop.WPods.v1"), address};
        AddPage(
            tabs, "En directo",
            "Datos del par vinculado en AirPodsDesktop. Para probar los controles sin WPods, abre "
            "Demo.",
            live);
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
    else {
        AddPage(
            tabs, "En directo",
            "Vincula primero tus auriculares en AirPodsDesktop y vuelve a abrir esta prueba. "
            "Puedes usar Demo sin auriculares.",
            nullptr);
    }

    auto *preview = new Gui::ControlsPanel{&tabs, demo.Name(), demoAddress};
    preview->findChild<QLabel *>("source")->hide();
    AddPage(
        tabs, "Demo",
        "DEMO · Datos simulados. Estos controles no cambian tus AirPods ni miden tu pulso.",
        preview);
    tabs.setCurrentIndex(address || smoke ? 0 : 1);
    tabs.show();

    if (smoke) {
        Core::AirPods::State ble{};
        ble.displayName = "AirPods Pro 3";
        ble.pods.left.battery = 70;
        sample->SetBluetoothState(ble);
        auto *left = sample->findChild<QLabel *>("battery0");
        if (!left || left->text() != "70%" ||
            sample->findChild<QPushButton *>("mode4")->isVisible())
            return 6;
        sample->SetBluetoothState(std::nullopt);
        if (left->text().contains("70"))
            return 7;
        tabs.setCurrentIndex(1);

        // Exercise the same executable, local pipe, resources and widget actions as a double click.
        QTimer::singleShot(12000, &app, [] { QCoreApplication::exit(4); });
        auto *probe = new QTimer{&app};
        QObject::connect(probe, &QTimer::timeout, &tabs, [preview, &tabs, step = 0]() mutable {
            auto *mode = preview->findChild<QPushButton *>("mode4");
            auto *pulse = preview->findChild<QPushButton *>("pulse");
            auto *reading = preview->findChild<QLabel *>("reading");
            if (!mode->isVisible() || !mode->isEnabled())
                return;
            if (step == 0) {
                mode->click();
                ++step;
            }
            else if (step == 1 && mode->isChecked()) {
                pulse->click();
                ++step;
            }
            else if (step == 2 && reading->text().contains("82")) {
                const auto file = qEnvironmentVariable("APD_PREVIEW_IMAGE");
                const bool saved = file.isEmpty() || tabs.grab().save(file);
                QCoreApplication::exit(saved ? 0 : 5);
            }
        });
        probe->start(100);
    }
    return app.exec();
}
