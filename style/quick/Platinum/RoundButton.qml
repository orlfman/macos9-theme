// SPDX-License-Identifier: BSD-2-Clause
import QtQuick
import QtQuick.Layouts
import org.kde.desktop 1.0 as KDE
import org.kde.kirigami as Kirigami

KDE.RoundButton {
    id: control

    // KDE's default background has a borderColor property in addition to
    // Rectangle's border. Leave caller-supplied backgrounds in charge.
    readonly property bool kdeBackground: control.background instanceof Rectangle
        && "borderColor" in control.background
    // The style's default is square. An app can still request a round shape.
    radius: bevel.active && kdeBackground ? 0 : Math.min(width, height) / 2
    readonly property bool platinumBevel: bevel.active && kdeBackground && radius === 0
    // KDE's stock content is a grid with an icon and a label. Bind both
    // directly because KDE reapplies the disabled palette to Theme.
    readonly property bool kdeContent: {
        const content = control.contentItem;
        return content instanceof GridLayout && content.children.length === 2
            && content.children[0] instanceof Kirigami.Icon
            && content.children[1] instanceof KDE.Label;
    }
    readonly property Item kdeIcon: kdeContent ? control.contentItem.children[0] : null
    readonly property Item kdeLabel: kdeContent ? control.contentItem.children[1] : null

    PlatinumItem {
        id: bevel
        elementType: "buttonbevel"
        anchors.fill: control.background
        z: control.background?.z ?? -1
        visible: control.platinumBevel && control.background.visible
        pressed: control.down || control.checked

        Rectangle {
            anchors.fill: parent
            anchors.margins: -1
            color: "transparent"
            border.color: "#6666cc"
            visible: control.visualFocus
        }
    }

    Binding {
        target: control.background
        property: "opacity"
        value: 0
        when: control.platinumBevel
    }
    Binding {
        target: control.kdeLabel
        property: "color"
        value: control.enabled ? "white" : "#eeeeee"
        when: control.platinumBevel && bevel.pressed && control.kdeLabel !== null
    }
    Binding {
        target: control.kdeIcon
        property: "color"
        value: control.enabled ? "white" : "#eeeeee"
        when: control.platinumBevel && bevel.pressed && control.kdeIcon !== null && control.icon.color.a === 0
    }
}
