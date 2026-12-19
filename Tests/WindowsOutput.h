// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <QString>
#include <QVector>

namespace WindowsOutput {

struct Endpoint {
    QString id;
    QString name;
    bool preferred{};
    int volume{};
    bool muted{};
};

QVector<Endpoint> List(uint64_t address);
// Resolve the endpoint again on every write. Never fall back to the default device.
bool Change(
    uint64_t address, const QString &id, std::optional<int> volume, std::optional<bool> mute);

} // namespace WindowsOutput
