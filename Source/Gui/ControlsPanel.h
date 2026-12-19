// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <optional>

#include <QDialog>

#include "../Core/AirPods.h"
#include "../Core/ControlsClient.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;

namespace Gui {

class ControlsPanel final : public QDialog
{
    Q_OBJECT

public:
    explicit ControlsPanel(
        QWidget *parent, QString pipe = QStringLiteral("AirPodsDesktop.WPods.v1"),
        std::optional<uint64_t> fixedAddress = std::nullopt);
    void AddLocalControls(QWidget *audio, QWidget *companion);
    void SetBluetoothState(const std::optional<Core::AirPods::State> &state);

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    struct Cell {
        QLabel *level{};
        QLabel *detail{};
        QProgressBar *bar{};
    };

    std::optional<Core::AirPods::State> _bluetooth;
    const std::optional<uint64_t> _fixedAddress;
    Core::ControlsClient _client;
    QLabel *_title, *_source, *_message, *_pulseValue, *_micStatus;
    QWidget *_advanced, *_micRow, *_pulseRow;
    QWidget *_companion{};
    QComboBox *_mic, *_side;
    QPushButton *_pulse;
    std::array<Cell, 3> _batteries{};
    std::array<QPushButton *, 4> _modes{};
    std::array<QCheckBox *, 4> _options{};

    uint64_t TargetAddress() const;
    void Refresh();
    void Send(const QString &action, int value);
    void UpdateTheme();
};

} // namespace Gui
