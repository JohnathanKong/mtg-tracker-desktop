#pragma once
#include <QStringList>

namespace tracker_policy {
// Keep the icon atlas order unchanged. Retire only the built-in tracker IDs;
// independently named custom trackers remain valid.
inline QStringList withoutRetired(QStringList trackers) {
    trackers.removeAll(QStringLiteral("commander_deaths"));
    trackers.removeAll(QStringLiteral("tickets"));
    trackers.removeAll(QStringLiteral("dungeon"));
    trackers.removeAll(QStringLiteral("initiative"));
    return trackers;
}
}
