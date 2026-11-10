import QtQuick
import Pulse.Ui

// The skin selector: every skin found (built-in and the user's folder) with its preview, author and
// version. Clicking one applies it at once, without restarting; one that cannot be used is greyed
// out and says why. The list is read again each time the dialog opens, so a skin dropped into the
// folder shows up straight away.
PulseDialog {
    id: root

    title: qsTr("Skins")
    width: Math.min(480, (parent ? parent.width : 480) - 32)

    onAboutToShow: SkinManager.rescan()

    // Why the requested skin is not the one in use (start-up fallback, or a switch that failed).
    Text {
        width: parent.width
        visible: SkinManager.failedSkin !== ""
        text: qsTr("The skin “%1” cannot be used: %2").arg(SkinManager.failedSkin).arg(SkinManager.failedReason)
        color: Theme.danger
        wrapMode: Text.WordWrap
        font.family: Theme.fontFamily
        font.pixelSize: 11
    }

    Repeater {
        model: SkinManager.skins

        Item {
            id: card

            required property var modelData
            readonly property bool usable: modelData.valid
            readonly property bool current: modelData.active

            width: root.width - 2 * root.padding
            height: Math.max(84, details.implicitHeight + 16)
            activeFocusOnTab: usable
            opacity: usable ? 1 : 0.55

            Accessible.role: Accessible.RadioButton
            Accessible.name: modelData.name
            Accessible.description: modelData.description
            Accessible.checkable: true
            Accessible.checked: current
            Accessible.onPressAction: card.choose()

            function choose() {
                if (usable)
                    SkinManager.apply(modelData.id)
            }

            Keys.onReturnPressed: choose()
            Keys.onSpacePressed: choose()

            Rectangle {
                anchors.fill: parent
                radius: 8
                color: tap.pressed ? Theme.pressed : (hover.hovered && card.usable ? Theme.hover : "transparent")
                border.width: card.activeFocus ? 2 : 1
                border.color: card.activeFocus ? Theme.focusRing : (card.current ? Theme.accent : Theme.border)
            }

            // The preview image the skin ships, or a sample drawn from its colours.
            Item {
                id: preview
                x: 8
                anchors.verticalCenter: parent.verticalCenter
                width: 120
                height: 68

                Rectangle {
                    anchors.fill: parent
                    radius: Math.min(card.modelData.cornerRadius, 12)
                    visible: !image.visible
                    color: card.modelData.colors.solidTint
                    border.width: 1
                    border.color: card.modelData.colors.border

                    Text {
                        x: 10
                        y: 8
                        text: "Aa"
                        color: card.modelData.colors.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                    Rectangle {
                        x: 40
                        y: 14
                        width: 56
                        height: 4
                        radius: 2
                        color: card.modelData.colors.accent
                    }
                    Rectangle {
                        x: 40
                        y: 22
                        width: 36
                        height: 3
                        radius: 1.5
                        color: card.modelData.colors.textMuted
                    }
                    Row {
                        x: 10
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 8
                        spacing: 3
                        Repeater {
                            model: 12
                            Rectangle {
                                required property int index
                                width: 6
                                height: 6 + 4 * ((index * 5) % 7)
                                radius: 2
                                anchors.bottom: parent.bottom
                                gradient: Gradient {
                                    GradientStop { position: 0; color: card.modelData.colors.spectrumEnd }
                                    GradientStop { position: 1; color: card.modelData.colors.spectrumStart }
                                }
                            }
                        }
                    }
                }
                Image {
                    id: image
                    anchors.fill: parent
                    visible: card.modelData.hasPreview && status === Image.Ready
                    source: card.modelData.hasPreview
                        ? "image://pulse-skin-preview/" + card.modelData.id + "?v=" + SkinManager.revision : ""
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    smooth: true
                }
            }

            Column {
                id: details
                anchors {
                    left: preview.right
                    leftMargin: 12
                    right: parent.right
                    rightMargin: 10
                    verticalCenter: parent.verticalCenter
                }
                spacing: 2

                Item {
                    width: parent.width
                    height: nameText.implicitHeight

                    Text {
                        id: nameText
                        anchors {
                            left: parent.left
                            right: badge.left
                            rightMargin: 6
                        }
                        text: card.modelData.name
                        color: Theme.text
                        elide: Text.ElideRight
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    Text {
                        id: badge
                        anchors.right: parent.right
                        visible: card.current
                        text: qsTr("In use")
                        color: Theme.accent
                        font.family: Theme.fontFamily
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        font.capitalization: Font.AllUppercase
                        font.letterSpacing: 0.8
                    }
                }
                Text {
                    width: parent.width
                    visible: text !== ""
                    text: {
                        const parts = [];
                        if (card.modelData.author !== "")
                            parts.push(qsTr("by %1").arg(card.modelData.author));
                        if (card.modelData.version !== "")
                            parts.push(qsTr("version %1").arg(card.modelData.version));
                        if (card.modelData.builtin)
                            parts.push(qsTr("built in"));
                        return parts.join(" · ");
                    }
                    color: Theme.textMuted
                    wrapMode: Text.WordWrap
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                }
                Text {
                    width: parent.width
                    visible: text !== ""
                    text: card.usable ? card.modelData.description : qsTr("Unusable: %1").arg(card.modelData.error)
                    color: card.usable ? Theme.text : Theme.danger
                    wrapMode: Text.WordWrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                }
            }

            HoverHandler {
                id: hover
                cursorShape: card.usable ? Qt.PointingHandCursor : Qt.ArrowCursor
            }
            TapHandler {
                id: tap
                acceptedButtons: Qt.LeftButton
                enabled: card.usable
                onTapped: card.choose()
            }
        }
    }

    Text {
        width: parent.width
        topPadding: 6
        text: qsTr("Your own skins go in this folder (a folder, or a .pulseskin file):\n%1").arg(SkinManager.userDir)
        color: Theme.textMuted
        wrapMode: Text.WrapAnywhere
        font.family: Theme.fontFamily
        font.pixelSize: 10
    }
    Row {
        topPadding: 4
        spacing: 8

        PulseTextButton {
            text: qsTr("Open skins folder")
            onClicked: SkinManager.openUserFolder()
        }
        PulseTextButton {
            text: qsTr("Refresh")
            onClicked: SkinManager.rescan()
        }
    }
}
