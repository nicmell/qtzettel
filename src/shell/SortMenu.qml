pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib
import QtZettel.Base

// NAV-11 and SRCH-07: the sort of the notes list, which the search follows
// too.
Menu {
    id: sorts

    required property AppConfiguration configuration

    SortItem {
        text: qsTr("Title")
        key: AppConfiguration.SortKey.Title
    }

    SortItem {
        text: qsTr("Last edit")
        key: AppConfiguration.SortKey.Modified
    }

    SortItem {
        text: qsTr("Creation")
        key: AppConfiguration.SortKey.Created
    }

    SortItem {
        text: qsTr("Word count")
        key: AppConfiguration.SortKey.Words
    }

    SortItem {
        text: qsTr("File name")
        key: AppConfiguration.SortKey.FileName
    }

    SortItem {
        text: qsTr("Open count")
        key: AppConfiguration.SortKey.OpenCount
    }

    MenuSeparator {}

    // Q-40
    MenuItem {
        checkable: true
        checked: sorts.configuration.sortDescending
        text: qsTr("Reverse order")
        onTriggered: sorts.configuration.sortDescending = !sorts.configuration.sortDescending
    }

    component SortItem: MenuItem {
        required property int key

        checkable: true
        autoExclusive: true
        checked: sorts.configuration.sortKey === key
        onTriggered: sorts.configuration.sortKey = key
    }
}
