pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// D14: the recycle bin of the open repository, with its expiry.
Page {
    id: page

    required property Workspace workspace
    readonly property MapTokens maps: Theme.maps as MapTokens

    signal closeRequested
    signal failed(message: string)

    objectName: "recycleBinPage"

    header: ToolBar {
        contentHeight: backButton.implicitHeight

        RowLayout {
            anchors.fill: parent

            ToolButton {
                id: backButton

                display: AbstractButton.IconOnly
                text: qsTr("Back")
                icon.source: "icons/arrow-left.svg"
                onClicked: page.closeRequested()
            }

            Label {
                variant: Label.Heading5
                elide: Label.ElideRight
                text: qsTr("Recycle bin")
                Layout.fillWidth: true
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // BIN-02
        ColumnLayout {
            spacing: page.maps.spacing.margin.marginXXS
            Layout.margins: page.maps.spacing.padding.paddingBase
            Layout.fillWidth: true

            RowLayout {
                spacing: page.maps.spacing.margin.marginXS

                Label {
                    text: qsTr("Delete items after")
                }

                SpinBox {
                    objectName: "binExpiry"
                    from: 0
                    to: page.workspace.maxBinExpiryDays
                    value: page.workspace.binExpiryDays
                    onValueModified: page.workspace.binExpiryDays = value
                }

                Label {
                    text: qsTr("days")
                }
            }

            Label {
                variant: Label.BodySmall
                text: qsTr("With 0, the bin keeps them.")
                wrapMode: Text.Wrap
                color: page.maps.colors.text.colorTextSecondary
                Layout.fillWidth: true
            }
        }

        ListView {
            id: items

            objectName: "binItems"
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: BinModel {
                id: bin

                workspace: page.workspace
                onFailed: message => page.failed(message)
            }

            delegate: ItemDelegate {
                id: item

                required property string itemId
                required property string name
                required property string detail

                width: ListView.view.width

                contentItem: RowLayout {
                    spacing: item.spacing

                    ColumnLayout {
                        spacing: 0
                        Layout.fillWidth: true

                        Label {
                            text: item.name
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            font.weight: page.maps.typography.fontWeightStrong
                            Layout.fillWidth: true
                        }

                        Label {
                            variant: Label.BodySmall
                            objectName: "binItemDetail"
                            text: item.detail
                            textFormat: Text.PlainText
                            elide: Text.ElideMiddle
                            color: page.maps.colors.text.colorTextSecondary
                            Layout.fillWidth: true
                        }
                    }

                    IconButton {
                        objectName: "restoreButton"
                        text: qsTr("Restore")
                        icon.source: "icons/arrow-counter-clockwise.svg"
                        onClicked: bin.restore(item.itemId)
                    }

                    IconButton {
                        objectName: "deleteForeverButton"
                        text: qsTr("Delete forever")
                        icon.source: "icons/trash.svg"
                        onClicked: {
                            confirmDelete.itemId = item.itemId;
                            confirmDelete.text = qsTr("Delete %1 forever? This cannot be undone.").arg(item.name);
                            confirmDelete.open();
                        }
                    }
                }
            }

            ScrollBar.vertical: ScrollBar {}
        }
    }

    Label {
        anchors.centerIn: parent
        visible: items.count === 0
        text: qsTr("The bin is empty")
        color: page.maps.colors.text.colorTextSecondary
    }

    ConfirmDialog {
        id: confirmDelete

        property string itemId

        title: qsTr("Delete forever")
        acceptText: qsTr("Delete forever")
        onAccepted: bin.deleteForever(confirmDelete.itemId)
    }
}
