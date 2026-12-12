pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme

// The sync of the open repository: its status, its remote and branch, "Sync
// now", "Open log", the triggers and the interval, and the reset. With no
// remote, the setup of one.
Page {
    id: page

    required property SyncController sync
    required property GitHubController github
    // The name of a new repository on GitHub.
    property string repositoryTitle
    readonly property MapTokens maps: Theme.maps as MapTokens

    signal closeRequested
    signal logRequested
    // GH-01: the user asked for the account page.
    signal gitHubRequested

    objectName: "syncPage"

    SyncActions {
        id: actions

        controller: page.sync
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
                text: qsTr("Sync")
                Layout.fillWidth: true
            }
        }
    }

    Flickable {
        objectName: "syncFields"
        anchors.fill: parent
        clip: true
        contentHeight: fields.implicitHeight + 2 * page.maps.spacing.padding.paddingLG
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: fields

            x: page.maps.spacing.padding.paddingLG
            y: page.maps.spacing.padding.paddingLG
            width: Math.min(parent.width - 2 * x, 640)
            spacing: page.maps.spacing.margin.marginXS

            Label {
                objectName: "syncStatus"
                text: page.sync.status
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }

            // GH-06
            Button {
                objectName: "syncSignIn"
                visible: page.sync.configured && page.sync.usesGitHub && !page.github.signedIn
                role: Button.Accent
                text: qsTr("Sign in to GitHub")
                onClicked: page.gitHubRequested()
            }

            // NFR-01: no sync before the user sets a remote.
            GitSetupForm {
                id: setupForm

                github: page.github
                keys: page.sync.keys
                visible: !page.sync.configured
                Layout.fillWidth: true
            }

            // GIT-06: a configured SSH remote takes another key, as after the
            // remove of its key.
            Label {
                visible: page.sync.configured && page.sync.usesSsh
                text: qsTr("SSH key of the remote")
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }

            SshKeyFields {
                id: keyFields

                keys: page.sync.keys
                visible: page.sync.configured && page.sync.usesSsh
                Layout.fillWidth: true
            }

            Button {
                objectName: "changeKeyButton"
                visible: page.sync.configured && page.sync.usesSsh
                enabled: keyFields.complete
                text: qsTr("Use this key")
                onClicked: actions.changeKey({
                    sshKey: keyFields.keyId,
                    privateKey: keyFields.privateKey,
                    passphrase: keyFields.passphrase
                })
            }

            Button {
                objectName: "connectButton"
                visible: !page.sync.configured
                enabled: setupForm.complete
                role: Button.Accent
                text: qsTr("Connect to a Git remote")
                onClicked: actions.connectRemote(setupForm.setup())
            }

            // GH-05
            Button {
                objectName: "publishButton"
                visible: !page.sync.configured
                text: qsTr("Publish to GitHub")
                onClicked: publishDialog.ask(page.repositoryTitle)
            }

            Label {
                visible: page.sync.configured
                text: qsTr("Remote: %1").arg(page.sync.remoteUrl)
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                Layout.fillWidth: true
            }

            Label {
                visible: page.sync.configured
                text: page.sync.branch === "" ? qsTr("Branch: the default of the remote") : qsTr("Branch: %1").arg(page.sync.branch)
                textFormat: Text.PlainText
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            // The buttons wrap under 600 px.
            Flow {
                visible: page.sync.configured
                spacing: page.maps.spacing.margin.marginXS
                Layout.fillWidth: true

                Button {
                    role: Button.Accent
                    enabled: page.sync.state !== SyncController.State.Queued && page.sync.state !== SyncController.State.Running
                    text: qsTr("Sync now")
                    icon.source: "icons/arrows-clockwise.svg"
                    onClicked: actions.syncNow()
                }

                Button {
                    text: qsTr("Open log")
                    onClicked: page.logRequested()
                }

                Button {
                    objectName: "resetButton"
                    role: Button.Danger
                    text: qsTr("Reset to remote")
                    onClicked: resetDialog.ask()
                }
            }

            Switch {
                visible: page.sync.configured
                text: qsTr("Sync on a schedule")
                checked: page.sync.scheduleTrigger
                onToggled: page.sync.scheduleTrigger = checked
            }

            // SYNC-05
            ComboBox {
                id: intervalBox

                visible: page.sync.configured && page.sync.scheduleTrigger
                textRole: "text"
                valueRole: "value"
                model: page.intervalChoices()
                currentIndex: intervalBox.indexOfValue(page.sync.intervalMinutes)
                onActivated: page.sync.intervalMinutes = intervalBox.currentValue
            }

            Switch {
                visible: page.sync.configured
                text: qsTr("Sync at the start of the app")
                checked: page.sync.appStartTrigger
                onToggled: page.sync.appStartTrigger = checked
            }

            Switch {
                visible: page.sync.configured
                text: qsTr("Sync after a save")
                checked: page.sync.saveTrigger
                onToggled: page.sync.saveTrigger = checked
            }

            Switch {
                visible: page.sync.configured
                text: qsTr("Sync on a refresh of the list")
                checked: page.sync.refreshTrigger
                onToggled: page.sync.refreshTrigger = checked
            }
        }

        ScrollBar.vertical: ScrollBar {}
    }

    Connections {
        target: page.sync

        function onConnected() {
            setupForm.clearSecret();
        }

        function onKeyChanged() {
            keyFields.clear();
        }
    }

    ResetDialog {
        id: resetDialog

        sync: page.sync
    }

    PublishDialog {
        id: publishDialog

        github: page.github
        onSignInRequested: page.gitHubRequested()
    }

    // The intervals of SYNC-05 as the values of a ComboBox, with their text.
    function intervalChoices(): list<var> {
        const intervals = page.sync.intervals;
        const choices = [];
        for (let index = 0; index < intervals.length; ++index)
            choices.push({
                value: intervals[index],
                text: page.intervalText(intervals[index])
            });
        return choices;
    }

    function intervalText(minutes: int): string {
        return minutes < 60 ? qsTr("Every %1 minutes").arg(minutes) : qsTr("Every %1 hours").arg(minutes / 60);
    }
}
