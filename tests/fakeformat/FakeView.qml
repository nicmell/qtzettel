import QtQuick
import QtUiLib
import QtZettel.Base

// The view of the format "fake" of the tests: the text of the file.
DocumentView {
    id: view

    objectName: "fakeView"
    actions: [
        DocumentAction {
            name: "fakeButton"
            text: qsTr("Fake")
            staysOnBar: true
        },
        DocumentAction {
            name: "fakeMenuAction"
            text: qsTr("Fake command")
            staysInMenu: true
        }
    ]

    FakeSession {
        id: session

        workspace: view.workspace
        onFailed: message => view.failed(message)
        onNotified: message => view.notified(message)
    }

    TextField {
        id: field

        objectName: "fakeText"
        anchors.left: parent.left
        anchors.right: parent.right
        text: session.text
        onTextChanged: session.text = field.text
    }
}
