pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// The open document: the bar, and the view of its format. The view stays for
// the next document of the same format.
Page {
    id: pane

    required property Workspace workspace
    required property AppConfiguration configuration
    required property FormatViews formats
    required property bool showsBackButton
    required property bool showsRightPanelButton
    // The view of the format, or null.
    // A cast runs only on a loaded item: the type of a cast to a QML type that
    // has no object yet has no QMetaObject (UBSan, 2026-12-17).
    readonly property DocumentView view: viewLoader.status === Loader.Ready ? viewLoader.item as DocumentView : null
    // The tabs of the right panel for the view.
    property list<formatPanel> panels
    // EDIT-14
    readonly property bool coversWindow: pane.view?.coversWindow ?? false
    readonly property MapTokens maps: Theme.maps as MapTokens
    readonly property bool narrow: pane.Window.width < 600

    signal backRequested
    signal rightPanelRequested
    // LINK-05
    signal folderShown
    signal failed(message: string)
    signal notified(message: string)

    // NAV-27: a place of the document, such as a line.
    function showPlace(place: int) {
        if (pane.view)
            pane.view.place = place;
    }

    // EDIT-04
    function leave() {
        openDocument.leave();
    }

    function loadView() {
        if (viewLoader.source === openDocument.view && viewLoader.status === Loader.Ready)
            return;
        if (openDocument.view.toString() === "") {
            viewLoader.source = "";
        } else {
            viewLoader.setSource(openDocument.view, {
                workspace: pane.workspace,
                configuration: pane.configuration
            });
        }
        pane.panels = viewLoader.status === Loader.Ready ? openDocument.panels : [];
        if (viewLoader.status === Loader.Error)
            pane.failed(qsTr("The view of %1 does not load").arg(pane.workspace.documentTitle));
    }

    // The buttons of the actions of the view.
    function makeActionButtons() {
        for (let index = actionRow.children.length - 1; index >= 0; --index)
            actionRow.children[index].destroy(); // qmllint disable compiler
        if (!pane.view)
            return;
        const actions = pane.view.actions;
        for (let index = 0; index < actions.length; ++index)
            actionButton.createObject(actionRow, {
                documentAction: actions[index]
            });
    }

    objectName: "documentPane"
    Component.onCompleted: pane.loadView()
    onViewChanged: pane.makeActionButtons()

    header: ToolBar {
        visible: !pane.coversWindow
        contentHeight: backButton.implicitHeight

        RowLayout {
            anchors.fill: parent

            ToolButton {
                id: backButton
                objectName: "backButton"
                visible: pane.showsBackButton
                display: AbstractButton.IconOnly
                text: qsTr("Back")
                icon.source: "icons/arrow-left.svg"
                onClicked: pane.backRequested()
            }

            Label {
                objectName: "documentTitle"
                variant: Label.Heading5
                elide: Label.ElideRight
                text: pane.workspace.documentTitle
                textFormat: Text.PlainText
                Layout.fillWidth: true
            }

            Label {
                objectName: "saveState"
                visible: text !== ""
                variant: Label.BodySmall
                text: pane.view?.status ?? ""
                color: pane.maps.colors.text.colorTextSecondary
            }

            // The actions of the view. findChild() reaches no delegate of a
            // Repeater, so the buttons are children of the row.
            RowLayout {
                id: actionRow

                spacing: 0
            }

            BarButton {
                objectName: "infoButton"
                visible: !pane.narrow
                enabled: pane.workspace.documentPath !== ""
                text: qsTr("Information")
                icon.source: "icons/info.svg"
                onClicked: infoDialog.open()
            }

            BarButton {
                objectName: "rightPanelButton"
                visible: pane.showsRightPanelButton && pane.panels.length > 0
                text: qsTr("Right panel")
                icon.source: "icons/sidebar-simple.svg"
                onClicked: pane.rightPanelRequested()
            }

            BarButton {
                objectName: "noteMenuButton"
                enabled: pane.workspace.documentPath !== ""
                text: qsTr("More")
                icon.source: "icons/dots-three-vertical.svg"
                onClicked: documentMenu.open()

                Menu {
                    id: documentMenu

                    y: parent.height

                    // Under 600 px, the actions that leave the bar, and the
                    // actions that stay in the menu.
                    Instantiator {
                        model: pane.view?.actions ?? []
                        onObjectAdded: (index, object) => documentMenu.insertItem(index, object as MenuItem)
                        onObjectRemoved: (index, object) => documentMenu.removeItem(object as MenuItem)

                        MenuItem {
                            required property DocumentAction modelData

                            // The view and its actions go before their items.
                            objectName: (modelData?.name ?? "") + "MenuItem"
                            visible: (modelData?.shown ?? false) && (modelData.staysInMenu || (pane.narrow && !modelData.staysOnBar))
                            height: visible ? implicitHeight : 0
                            action: modelData
                        }
                    }

                    MenuItem {
                        objectName: "infoMenuItem"
                        visible: pane.narrow
                        height: visible ? implicitHeight : 0
                        text: qsTr("Information")
                        onTriggered: infoDialog.open()
                    }

                    // D2
                    MenuItem {
                        text: qsTr("Show in Finder")
                        onTriggered: openDocument.showInFolder()
                    }
                }
            }
        }
    }

    OpenDocument {
        id: openDocument

        workspace: pane.workspace
        formats: pane.formats
        onFailed: message => pane.failed(message)
        // A view that the Loader makes in a handler of documentChanged loses
        // its delegates: "Cannot create delegate" and "Object or context
        // destroyed during incubation" (measured on 2026-12-17).
        onViewChanged: Qt.callLater(pane.loadView)
    }

    DocumentInfoDialog {
        id: infoDialog

        workspace: pane.workspace
        information: pane.view?.information ?? null
        onRenameRequested: {
            renameDialog.name = openDocument.editableName;
            renameDialog.open();
        }
        onDeleteRequested: deleteDialog.open()
    }

    RenameDialog {
        id: renameDialog

        objectName: "noteRenameDialog"
        onAccepted: openDocument.rename(renameDialog.name)
    }

    ConfirmDialog {
        id: deleteDialog

        objectName: "noteDeleteDialog"
        title: qsTr("Delete")
        text: qsTr("Move %1 to the recycle bin?").arg(pane.workspace.documentTitle)
        acceptText: qsTr("Delete")
        onAccepted: openDocument.moveToBin()
    }

    Connections {
        target: pane.view

        function onFailed(message: string) {
            pane.failed(message);
        }

        function onNotified(message: string) {
            pane.notified(message);
        }

        function onFolderShown() {
            pane.folderShown();
        }
    }

    Loader {
        id: viewLoader

        anchors.fill: parent
        visible: pane.workspace.documentPath !== ""
        focus: true
    }

    // A view that does not load: the file, and its folder.
    ColumnLayout {
        anchors.centerIn: parent
        visible: viewLoader.status === Loader.Error && pane.workspace.documentPath !== ""
        spacing: pane.maps.spacing.margin.marginSM

        Label {
            objectName: "viewError"
            text: pane.workspace.documentTitle
            textFormat: Text.PlainText
            Layout.alignment: Qt.AlignHCenter
        }

        Button {
            text: qsTr("Show in Finder")
            Layout.alignment: Qt.AlignHCenter
            onClicked: openDocument.showInFolder()
        }
    }

    Label {
        anchors.centerIn: parent
        visible: pane.workspace.documentPath === ""
        text: qsTr("No note is open")
        color: pane.maps.colors.text.colorTextSecondary
    }

    Component {
        id: actionButton

        BarButton {
            required property DocumentAction documentAction

            // The view and its actions go before their buttons.
            objectName: documentAction?.name ?? ""
            visible: (documentAction?.shown ?? false) && !documentAction.staysInMenu && (documentAction.staysOnBar || !pane.narrow)
            display: (documentAction?.showsText ?? false) ? AbstractButton.TextOnly : AbstractButton.IconOnly
            action: documentAction
        }
    }

    component BarButton: ToolButton {
        display: AbstractButton.IconOnly
        ToolTip.text: text
        ToolTip.visible: hovered
    }
}
