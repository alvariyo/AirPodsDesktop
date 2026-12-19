// SPDX-License-Identifier: GPL-3.0-or-later

#include "ControlsClient.h"

#include <utility>

#include <QJsonDocument>
#include <QRegularExpression>

namespace Core {

namespace {
constexpr int kMaxFrame = 4096;
}

ControlsClient::ControlsClient(QString pipeName) : _pipeName{std::move(pipeName)}
{
    _socket.setReadBufferSize(kMaxFrame + 1);
    _poll.setInterval(1000);
    connect(&_poll, &QTimer::timeout, this, &ControlsClient::Poll);
    connect(&_socket, &QLocalSocket::connected, this, &ControlsClient::Poll);
    connect(&_socket, &QLocalSocket::readyRead, this, &ControlsClient::Receive);
    connect(&_socket, &QLocalSocket::disconnected, this, &ControlsClient::Reset);
    connect(&_socket, &QLocalSocket::errorOccurred, this, &ControlsClient::Reset);
}

ControlsClient::~ControlsClient()
{
    _socket.disconnect(this);
    _socket.abort();
}

void ControlsClient::SetTarget(uint64_t address)
{
    if (_address == address)
        return;
    _poll.stop();
    _address = address;
    Reset();
    if (address != 0) {
        _poll.start();
        Poll();
    }
}

void ControlsClient::Reset()
{
    _state = {};
    _buffer.clear();
    _waiting = _command = _failed = _otherPair = false;
    if (_socket.state() != QLocalSocket::UnconnectedState) {
        _socket.abort();
    }
    emit Changed();
}

void ControlsClient::Poll()
{
    if (!_address)
        return;
    if (_waiting || _socket.state() == QLocalSocket::ConnectingState) {
        if (_deadline.hasExpired())
            Reset();
        return;
    }
    if (_socket.state() == QLocalSocket::UnconnectedState) {
        _deadline = QDeadlineTimer{5000};
        _socket.connectToServer(_pipeName);
    }
    else if (_socket.state() == QLocalSocket::ConnectedState) {
        Write({{"action", "read"}});
    }
}

void ControlsClient::Send(const QString &action, int value)
{
    if (_command || _state.isEmpty() || !_address ||
        _socket.state() != QLocalSocket::ConnectedState)
        return;

    // A read may be in flight. Never let a click apply after its session has changed.
    if (_waiting) {
        _failed = true;
        emit Changed();
        return;
    }
    _failed = false;
    _command = true;
    Write({{"action", action}, {"value", value}, {"token", _state.value("token")}});
    emit Changed();
}

void ControlsClient::Write(const QJsonObject &request)
{
    const auto frame = QJsonDocument{request}.toJson(QJsonDocument::Compact) + '\n';
    _waiting = true;
    _deadline = QDeadlineTimer{5000};
    if (_socket.write(frame) != frame.size())
        Reset();
}

void ControlsClient::Receive()
{
    _buffer += _socket.readAll();
    if (!_waiting || _buffer.size() > kMaxFrame) {
        Reset();
        return;
    }
    if (!_buffer.contains('\n'))
        return;
    const auto reply = QJsonDocument::fromJson(_buffer).object();
    _buffer.clear();
    if (!reply.value("ready").isBool() || !reply.value("ok").isBool()) {
        Reset();
        return;
    }

    _waiting = false;
    if (_command)
        _failed = !reply.value("ok").toBool();
    _command = false;
    _otherPair = false;
    _state = {};
    if (reply.value("ready").toBool()) {
        static const QRegularExpression address{"^[0-9A-Fa-f]{12}$"};
        static const QRegularExpression token{"^[0-9a-f]{32}$"};
        const auto id = reply.value("address").toString();
        if (!address.match(id).hasMatch() ||
            !token.match(reply.value("token").toString()).hasMatch())
        {
            Reset();
            return;
        }
        _otherPair = id.toULongLong(nullptr, 16) != _address;
        if (!_otherPair)
            _state = reply;
    }
    emit Changed();
}

} // namespace Core
