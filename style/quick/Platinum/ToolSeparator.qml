// SPDX-License-Identifier: BSD-2-Clause
import QtQuick
import org.kde.desktop 1.0 as KDE
import org.kde.kirigami as Kirigami

KDE.ToolSeparator {
    id: control

    contentItem: PlatinumItem {
        id: line
        elementType: "toolseparator"
        horizontal: control.horizontal
        implicitWidth: line.active && !horizontal ? 2 : kdeLine.implicitWidth
        implicitHeight: line.active && horizontal ? 2 : kdeLine.implicitHeight

        Kirigami.Separator {
            id: kdeLine
            anchors.fill: parent
            visible: !line.active
            implicitWidth: control.horizontal ? 40 - 2 * Kirigami.Units.smallSpacing : 1
            implicitHeight: control.horizontal ? 1 : 40 - 2 * Kirigami.Units.smallSpacing
        }
    }
}
