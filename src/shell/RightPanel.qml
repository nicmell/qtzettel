pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtZettel.Base

// NAV-26: the tabs that the format of the open document gives, such as the
// outline, the backlinks and the tags of a note. The column and the drawer of
// the window show the same panel, so its tab stays.
Item {
    id: panel

    required property Workspace workspace
    // The view of the open document, or null.
    required property DocumentView view
    required property list<formatPanel> panels
    // The sources of the tabs that makeTabs() made.
    property string tabSources
    // The name of the tab that the user picked last. A new set of tabs with
    // that name shows it.
    property string pickedTab
    // True while makeTabs() changes the tabs, which is no pick of the user.
    property bool makingTabs

    // NAV-27: a place of the open document to show.
    signal placeRequested(place: int)
    // A tab opened another document.
    signal navigated
    signal failed(message: string)

    // Makes the tabs of `panels`, if they changed. findChild() reaches no
    // delegate of a Repeater, so each tab and its page are children of the
    // panel.
    function makeTabs() {
        let sources = "";
        for (let index = 0; index < panel.panels.length; ++index)
            sources += panel.panels[index].source + " ";
        if (sources === panel.tabSources)
            return;
        panel.makingTabs = true;
        while (tabs.count > 0)
            tabs.removeItem(tabs.itemAt(0));
        for (let index = tabPages.children.length - 1; index >= 0; --index)
            tabPages.children[index].destroy(); // qmllint disable compiler
        panel.tabSources = "";
        // The list of the TabBar of QtUiLib scrolls its first tab off its
        // start if the tab comes while the bar has no width.
        if (panel.width <= 0) {
            panel.makingTabs = false;
            return;
        }
        panel.tabSources = sources;
        for (let index = 0; index < panel.panels.length; ++index) {
            const tab = panel.panels[index];
            tabButton.createObject(tabs, {
                objectName: tab.name + "Tab",
                text: tab.title
            });
            tabPage.createObject(tabPages, {
                tabSource: tab.source
            });
        }
        let picked = 0;
        for (let index = 0; index < panel.panels.length; ++index) {
            if (panel.panels[index].name === panel.pickedTab)
                picked = index;
        }
        tabs.currentIndex = picked;
        panel.makingTabs = false;
    }

    objectName: "rightPanel"
    Component.onCompleted: panel.makeTabs()
    onPanelsChanged: panel.makeTabs()
    onWidthChanged: panel.makeTabs()

    Component {
        id: tabButton

        TabButton {}
    }

    Component {
        id: tabPage

        Loader {
            id: page

            required property url tabSource
            readonly property DocumentPanel content: page.status === Loader.Ready ? page.item as DocumentPanel : null

            Component.onCompleted: page.setSource(page.tabSource, {
                workspace: panel.workspace,
                view: panel.view
            })

            Binding {
                target: page.content
                property: "view"
                value: panel.view
                when: page.content !== null
            }

            Connections {
                target: page.content

                function onPlaceRequested(place: int) {
                    panel.placeRequested(place);
                }

                function onNavigated() {
                    panel.navigated();
                }

                function onFailed(message: string) {
                    panel.failed(message);
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TabBar {
            id: tabs

            objectName: "rightPanelTabs"
            onCurrentIndexChanged: {
                if (!panel.makingTabs && tabs.currentIndex >= 0 && tabs.currentIndex < panel.panels.length)
                    panel.pickedTab = panel.panels[tabs.currentIndex].name;
            }
            Layout.fillWidth: true
        }

        StackLayout {
            id: tabPages

            currentIndex: tabs.currentIndex
            Layout.fillWidth: true
            Layout.fillHeight: true
        }
    }
}
