pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtZettel.Base

// GH-03 and GH-04: the repositories of the GitHub account, with a filter, to
// clone one, or a new private repository on GitHub. With no account, a button
// that asks for a token.
AdaptiveDialog {
    id: picker

    required property GitHubController github
    // The row "New private repository on GitHub" is chosen.
    property bool creates

    signal signInRequested

    objectName: "gitHubPicker"
    title: qsTr("Choose a repository")
    acceptText: qsTr("Clone")
    acceptEnabled: picker.github.signedIn && !picker.github.busy && (picker.creates ? nameField.text.trim() !== "" : list.currentIndex >= 0)
    onOpenedChanged: {
        if (!picker.opened || !picker.github.signedIn)
            return;
        picker.creates = false;
        filterField.text = "";
        nameField.text = "";
        list.currentIndex = -1;
        actions.loadRepositories();
    }
    onAccepted: {
        if (picker.creates)
            actions.createAndClone(nameField.text);
        else
            actions.clone(list.currentIndex);
    }

    GitHubActions {
        id: actions

        controller: picker.github
    }

    Label {
        visible: !picker.github.signedIn
        text: qsTr("Sign in to GitHub with a personal access token to list its repositories.")
        wrapMode: Text.Wrap
        Layout.fillWidth: true
    }

    Button {
        objectName: "pickerSignIn"
        visible: !picker.github.signedIn
        role: Button.Accent
        text: qsTr("Sign in to GitHub")
        onClicked: {
            picker.close();
            picker.signInRequested();
        }
    }

    TextField {
        id: filterField

        objectName: "gitHubFilter"
        visible: picker.github.signedIn
        placeholderText: qsTr("Filter")
        inputMethodHints: Qt.ImhNoAutoUppercase
        Layout.fillWidth: true
        onTextChanged: {
            picker.github.repositories.filter = filterField.text;
            list.currentIndex = -1;
        }
    }

    ListView {
        id: list

        objectName: "gitHubRepositoryList"
        visible: picker.github.signedIn
        clip: true
        currentIndex: -1
        boundsBehavior: Flickable.StopAtBounds
        model: picker.github.repositories
        Layout.fillWidth: true
        Layout.preferredHeight: picker.maps.size.control.controlHeight * 7

        delegate: ItemDelegate {
            id: row

            required property int index
            required property string fullName
            required property bool privateRepository

            width: ListView.view.width
            highlighted: row.ListView.isCurrentItem && !picker.creates
            onClicked: {
                picker.creates = false;
                list.currentIndex = row.index;
            }

            contentItem: RowLayout {
                spacing: row.spacing

                Label {
                    text: row.fullName
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                }

                Label {
                    text: row.privateRepository ? qsTr("Private") : qsTr("Public")
                    color: picker.maps.colors.text.colorTextSecondary
                }
            }
        }

        ScrollBar.vertical: ScrollBar {}
    }

    ItemDelegate {
        objectName: "newGitHubRepository"
        visible: picker.github.signedIn
        highlighted: picker.creates
        icon.source: "icons/plus.svg"
        text: qsTr("New private repository on GitHub")
        Layout.fillWidth: true
        onClicked: picker.creates = true
    }

    TextField {
        id: nameField

        visible: picker.github.signedIn && picker.creates
        placeholderText: qsTr("Name of the repository on GitHub")
        inputMethodHints: Qt.ImhNoAutoUppercase
        Layout.fillWidth: true
    }
}
