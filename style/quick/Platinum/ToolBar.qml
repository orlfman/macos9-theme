// SPDX-License-Identifier: BSD-2-Clause
import QtQuick
import org.kde.desktop 1.0 as KDE
import org.kde.desktop.private as Private

KDE.ToolBar {
    id: bar

    background: Rectangle {
        implicitHeight: kdeBackground.implicitHeight
        color: styleProbe.active ? bar.palette.window : "transparent"

        PlatinumItem { id: styleProbe }

        Private.DefaultToolBarBackground {
            id: kdeBackground
            control: bar
            anchors.fill: parent
            visible: !styleProbe.active
        }
    }
}
