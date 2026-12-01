// SPDX-License-Identifier: BSD-2-Clause
import QtQml
import org.kde.plasma.private.kicker as Kicker

QtObject {
    id: root

    readonly property var args: Qt.application.arguments
    readonly property string client: args[args.length - 2]
    readonly property string favorite: args[args.length - 1]

    property Kicker.KAStatsFavoritesModel favorites: Kicker.KAStatsFavoritesModel {}

    property Instantiator rows: Instantiator {
        model: root.favorites
        delegate: QtObject { required property string favoriteId }
    }

    property Timer start: Timer {
        running: true
        repeat: true
        interval: 50
        onTriggered: {
            // KActivities::Consumer::Running is 2.
            if (!root.favorites.activities.currentActivity
                    || root.favorites.activities.serviceStatus !== 2)
                return;

            stop();
            root.favorites.initForClient(root.client);
            for (let i = 0; i < root.rows.count; ++i) {
                if (root.rows.objectAt(i).favoriteId === root.favorite) {
                    root.favorites.moveRow(i, 0);
                    Qt.exit(0);
                    return;
                }
            }
            Qt.exit(1);
        }
    }
}
