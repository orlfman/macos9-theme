// SPDX-License-Identifier: BSD-2-Clause
import QtQuick
import org.kde.desktop 1.0 as KDE
import org.kde.kirigami as Kirigami

KDE.GroupBox {
    id: control
    readonly property bool platinumFrame: frame?.active === true && control.background === frame
    readonly property real labelLeft: platinumFrame ? Math.max(leftPadding, 13) : leftPadding
    readonly property real labelRight: platinumFrame ? Math.max(rightPadding, 13) : rightPadding

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            contentWidth + leftPadding + rightPadding,
                            implicitLabelWidth + labelLeft + labelRight)

    label: KDE.Label {
        x: control.labelLeft
        width: Math.max(0, control.width - control.labelLeft - control.labelRight)
        text: control.title
        font: control.font
        color: Kirigami.Theme.textColor
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }

    background: PlatinumItem {
        id: frame
        elementType: "groupframe"

        titleRect: {
            const label = control.label;
            if (!label || !label.visible || label.width <= 0) {
                return Qt.rect(0, 0, 0, 0);
            }
            const inkWidth = Math.min(label.width, label.contentWidth ?? label.width);
            const spare = label.width - inkWidth;
            const offset = label.effectiveHorizontalAlignment === Text.AlignRight ? spare
                : label.effectiveHorizontalAlignment === Text.AlignHCenter ? spare / 2 : 0;
            // Text meets the frame at its baseline. Other labels straddle it.
            const titleHeight = label.baselineOffset > 0 ? label.baselineOffset : label.height / 2;
            return Qt.rect(label.x + offset - x, label.y - y, inkWidth, titleHeight);
        }

        Rectangle {
            anchors.fill: parent
            visible: !frame.active
            color: "transparent"
            border.color: Kirigami.ColorUtils.linearInterpolation(
                Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, Kirigami.Theme.frameContrast)
        }
    }
}
