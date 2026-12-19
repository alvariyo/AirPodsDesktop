// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QProcess>
#include <QString>

namespace Portable {

class Companion final
{
public:
    ~Companion();
    QString Availability() const;
    QString Start();
    void Stop();
    static bool CheckBundle();

private:
    QProcess _client;
    void *_close{};
    QString _runtime;
};

} // namespace Portable
