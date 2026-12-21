// SPDX-License-Identifier: LGPL-2.1-or-later

#ifndef PLAYERSELECTION_H
#define PLAYERSELECTION_H

#include <QHash>
#include <QString>

namespace MediaControlInternal {

inline QString chooseAutoPlayer(const QHash<QString, QString> &statuses, const QString &currentService)
{
    const auto current = statuses.constFind(currentService);
    if (current != statuses.cend() && current.value() == QLatin1String("Playing"))
        return currentService;

    for (auto it = statuses.constBegin(); it != statuses.constEnd(); ++it) {
        if (it.value() == QLatin1String("Playing"))
            return it.key();
    }

    if (current != statuses.cend())
        return currentService;
    return statuses.isEmpty() ? QString() : statuses.constBegin().key();
}

} // namespace MediaControlInternal

#endif
