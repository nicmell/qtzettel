pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// GH-01 and GH-02: the personal access token of GitHub, and its account.
Page {
    id: page

    required property GitHubController github
    readonly property MapTokens maps: Theme.maps as MapTokens

    signal closeRequested

    objectName: "gitHubAccountPage"

    GitHubActions {
        id: actions

        controller: page.github
    }

    Connections {
        target: page.github

        function onAccountChanged() {
            tokenField.text = "";
        }
    }

    header: ToolBar {
        RowLayout {
            anchors.fill: parent

            ToolButton {
                display: AbstractButton.IconOnly
                text: qsTr("Back")
                icon.source: "icons/arrow-left.svg"
                onClicked: page.closeRequested()
            }

            Label {
                variant: Label.Heading5
                elide: Label.ElideRight
                text: qsTr("GitHub")
                Layout.fillWidth: true
            }
        }
    }

    Flickable {
        anchors.fill: parent
        clip: true
        contentHeight: fields.implicitHeight + 2 * page.maps.spacing.padding.paddingLG
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: fields

            x: page.maps.spacing.padding.paddingLG
            y: page.maps.spacing.padding.paddingLG
            width: Math.min(parent.width - 2 * x, 640)
            spacing: page.maps.spacing.margin.marginSM

            Label {
                visible: page.github.signedIn
                text: qsTr("Signed in as %1").arg(page.github.login)
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }

            Button {
                objectName: "gitHubSignOut"
                visible: page.github.signedIn
                role: Button.Danger
                text: qsTr("Sign out")
                onClicked: actions.signOut()
            }

            Label {
                visible: !page.github.signedIn
                text: qsTr("1. Make a personal access token on GitHub.")
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }

            Button {
                visible: !page.github.signedIn
                text: qsTr("Open the token page of GitHub")
                onClicked: Qt.openUrlExternally(page.github.tokenPage)
            }

            Label {
                visible: !page.github.signedIn
                color: page.maps.colors.text.colorTextSecondary
                text: qsTr("A classic token needs the scope repo. A fine-grained token needs read and write access to contents. To create repositories it also needs the administration permission.")
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }

            Label {
                visible: !page.github.signedIn
                text: qsTr("2. Paste the token, and sign in.")
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }

            TextField {
                id: tokenField

                objectName: "gitHubToken"
                visible: !page.github.signedIn
                echoMode: TextInput.Password
                inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
                Layout.fillWidth: true
            }

            Button {
                objectName: "gitHubSignIn"
                visible: !page.github.signedIn
                enabled: tokenField.text.trim() !== "" && !page.github.busy
                role: Button.Accent
                text: qsTr("Sign in")
                onClicked: actions.signIn(tokenField.text)
            }
        }

        ScrollBar.vertical: ScrollBar {}
    }
}
