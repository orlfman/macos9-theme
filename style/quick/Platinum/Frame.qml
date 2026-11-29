// SPDX-License-Identifier: BSD-2-Clause
import QtQuick
import org.kde.desktop 1.0 as KDE
import org.kde.kirigami as Kirigami

KDE.Frame {
    background: PlatinumItem {
        id: frame
        elementType: "frame"

        Rectangle {
            anchors.fill: parent
            visible: !frame.active
            color: "transparent"
            radius: Kirigami.Units.cornerRadius
            border.color: Kirigami.ColorUtils.linearInterpolation(
                Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, Kirigami.Theme.frameContrast)
        }
    }
}
