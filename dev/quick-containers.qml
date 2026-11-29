// SPDX-License-Identifier: BSD-2-Clause
import QtQuick
import QtQuick.Controls

ApplicationWindow {
    id: window
    width: 480
    height: 404
    visible: true
    color: "#ead8fa"
    property int steps: 3

    function prepare(step) {
        if (step === 2 && Qt.application.arguments.includes("--switch-to-fusion"))
            frame.background.setApplicationStyle("Fusion")
        button.down = step === 1
        if (step === 0) {
            popup.open()
            customPopup.open()
            const position = toolbarSeparator.mapToItem(window.contentItem, 0, 0)
            console.log("TOOL-SEPARATOR", Math.round(position.x), Math.round(position.y + toolbarSeparator.height / 2))
        }
    }

    Popup {
        id: popup
        x: 18; y: 16; width: 140; height: 54
        enter: null
        closePolicy: Popup.NoAutoClose
        Label { text: "Popup" }
    }
    Popup {
        id: customPopup
        x: 178; y: 16; width: 105; height: 54
        enter: null
        closePolicy: Popup.NoAutoClose
        background: Rectangle { color: "#128060" }
    }
    RoundButton {
        x: 328; y: 20; width: 80; height: 36
        text: "Round"
        radius: 16
    }
    Frame {
        id: frame
        x: 18; y: 90; width: 140; height: 58
        Label { text: "Frame" }
    }
    GroupBox {
        x: 178; y: 90; width: 130; height: 58
        title: "Desktop"
    }
    GroupBox {
        x: 328; y: 90; width: 130; height: 58
        title: "Desktop"
        LayoutMirroring.enabled: true
        LayoutMirroring.childrenInherit: true
    }
    GroupBox {
        x: 328; y: 164; width: 130; height: 50
    }
    ToolBar {
        x: 18; y: 164; width: 290; height: 50
        Row {
            spacing: 8
            ToolButton { text: "Back" }
            ToolSeparator { id: toolbarSeparator; height: 36 }
            ToolButton { text: "Forward" }
        }
    }
    ToolSeparator {
        x: 18; y: 225; width: 80
        orientation: Qt.Horizontal
    }
    RoundButton {
        id: button
        x: 20; y: 252; width: 80; height: 36
        text: "Run"
    }
    RoundButton {
        x: 116; y: 252; width: 80; height: 36
        text: "Set"
        checkable: true
        checked: true
    }
    RoundButton {
        x: 212; y: 252; width: 80; height: 36
        text: "Flat"
        flat: true
    }
    RoundButton {
        x: 312; y: 252; width: 80; height: 36
        text: "Custom"
        background: Rectangle { radius: 12; color: "#128060" }
    }
    SplitView {
        x: 18; y: 298; width: 206; height: 22
        Rectangle { SplitView.preferredWidth: 80; color: "#128060" }
        Rectangle { color: "#128060" }
    }
    SplitView {
        x: 412; y: 230; width: 46; height: 90
        orientation: Qt.Vertical
        Rectangle { SplitView.preferredHeight: 30; color: "#128060" }
        Rectangle { color: "#128060" }
    }
    RoundButton {
        x: 20; y: 334; width: 80; height: 36
        text: "Locked"
        enabled: false
        checkable: true
        checked: true
    }
    GroupBox {
        x: 116; y: 334; width: 140; height: 58
        label: Row {
            x: 13
            Rectangle { width: 42; height: 18; color: "#128060" }
        }
    }
    RoundButton {
        x: 268; y: 334; width: 40; height: 36
        icon.name: "list-add"
        checkable: true
        checked: true
    }
    RoundButton {
        x: 316; y: 334; width: 40; height: 36
        icon.name: "list-add"
        enabled: false
        checkable: true
        checked: true
    }
    RoundButton {
        x: 364; y: 334; width: 40; height: 36
        icon.name: "list-add"
        icon.color: "#128060"
        checkable: true
        checked: true
    }
}
