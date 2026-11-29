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
    trackers.removeAll(QStringLiteral("monarch"));
    trackers.removeAll(QStringLiteral("citys_blessing"));
    trackers.removeAll(QStringLiteral("emblems"));
    // A single old pool has no known colour; do not guess or copy its value.
    trackers.removeAll(QStringLiteral("mana_pool"));
    return trackers;
}
}
