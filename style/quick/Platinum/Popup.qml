// SPDX-License-Identifier: BSD-2-Clause
import QtQuick
import org.kde.desktop 1.0 as KDE
import org.kde.kirigami as Kirigami

KDE.Popup {
    background: PlatinumItem {
        id: panel
        elementType: "menu"

        Kirigami.ShadowedRectangle {
            anchors.fill: parent
            visible: !panel.active
            radius: Kirigami.Units.cornerRadius
            color: Kirigami.Theme.backgroundColor
            border.width: 1
            border.color: Kirigami.ColorUtils.linearInterpolation(
                color, Kirigami.Theme.textColor, Kirigami.Theme.frameContrast)
            shadow.yOffset: 4
            shadow.color: Qt.rgba(0, 0, 0, 0.3)
            shadow.size: 8
        }
    }
}
