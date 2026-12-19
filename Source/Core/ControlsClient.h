// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

#include <QDeadlineTimer>
#include <QJsonObject>
#include <QLocalSocket>
#include <QTimer>

namespace Core {

// A short-lived connection, owned by the open panel. No command is queued across reconnects.
class ControlsClient final : public QObject
{
    Q_OBJECT

public:
    explicit ControlsClient(QString pipeName = QStringLiteral("AirPodsDesktop.WPods.v1"));
    ~ControlsClient() override;
    void SetTarget(uint64_t address);
    void Send(const QString &action, int value);

    const QJsonObject &State() const
    {
        return _state;
    }
    bool OtherPair() const
    {
        return _otherPair;
    }
    bool Pending() const
    {
        return _command;
    }
    bool Failed() const
    {
        return _failed;
    }

signals:
    void Changed();

private:
    QString _pipeName;
    QLocalSocket _socket;
    QTimer _poll;
    QDeadlineTimer _deadline;
    uint64_t _address{};
    QJsonObject _state;
    QByteArray _buffer;
    bool _waiting{};
    bool _command{};
    bool _failed{};
    bool _otherPair{};

    void Poll();
    void Write(const QJsonObject &request);
    void Receive();
    void Reset();
};

} // namespace Core
