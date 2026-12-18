pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// PDF-01 to PDF-07, PDF-09 and PDF-10: the open PDF file, in one column of
// pages.
DocumentView {
    id: view

    readonly property MapTokens maps: Theme.maps as MapTokens
    readonly property bool ready: document.state === PdfFile.Ready
    readonly property bool problemShown: document.state === PdfFile.Broken || document.state === PdfFile.Unsupported
    readonly property point center: Qt.point(pages.width / 2, pages.height / 2)
    // True from a password of the user until the answer of its load.
    property bool unlocking
    // For the panels.
    final readonly property PdfFile pdfFile: document
    final readonly property int currentPage: pageState.currentPage
    final readonly property bool darkPages: pageState.dark
    // A panel writes the place on the page of `place`, in points from its
    // top, before it asks for the page.
    final property real placeTop: -1
    // PDF-09: true once the last place of the document shows. The view keeps
    // its changes from then on.
    property bool restored
    // The revision of the file when the last place of a new document was
    // asked for. The place goes to a later one.
    property int placeRevision: -1
    // The term of a find that a fragment asked for, until it shows.
    property string findTerm

    function zoomTo(scale: real) {
        pages.zoomAround(scale, view.center);
    }

    function zoomBy(factor: real) {
        pages.zoomAround(pageState.renderScale * factor, view.center);
    }

    function setZoomMode(mode: int) {
        pages.setZoomMode(mode);
    }

    function rotate() {
        pages.rotate();
    }

    function goToPage(page: int) {
        pages.jumpTo(page, -1);
    }

    // The place and the find that the shell asked for, once the pages are
    // there and after the last place.
    function showPlace() {
        if (pages.count === 0 || !view.restored)
            return;
        if (view.place >= 0) {
            pages.jumpTo(Math.min(view.place, pages.count - 1), view.placeTop);
            view.place = -1;
            view.placeTop = -1;
        }
        if (view.findTerm !== "") {
            findBar.visible = true;
            findField.text = view.findTerm;
            view.findTerm = "";
        }
    }

    // PDF-09
    function restorePlace() {
        if (view.restored || !lastPlace.known || pages.count === 0 || document.revision <= view.placeRevision)
            return;
        pageState.pageRotation = lastPlace.rotation;
        pageState.dark = lastPlace.dark;
        pageState.customScale = lastPlace.scale;
        pageState.zoomMode = lastPlace.zoomMode;
        pages.forceLayout();
        pages.showPart(Math.min(lastPlace.page, pages.count - 1), lastPlace.offset);
        view.restored = true;
        view.showPlace();
    }

    function keepPlace() {
        if (!view.restored || pages.count === 0)
            return;
        const top = pages.topPage();
        if (top >= 0) {
            lastPlace.page = top;
            lastPlace.offset = pages.topOffset();
        }
        lastPlace.zoomMode = pageState.zoomMode;
        lastPlace.scale = pageState.customScale;
        lastPlace.rotation = pageState.pageRotation;
        lastPlace.dark = pageState.dark;
    }

    // PDF-07
    function openFind() {
        findBar.visible = true;
        finder.term = findField.text;
        findField.selectAll();
        findField.forceActiveFocus();
    }

    function closeFind() {
        findBar.visible = false;
        finder.term = "";
        pages.forceActiveFocus();
    }

    // Scrolls the current match into view, if it is out of it.
    function showMatch() {
        const box = finder.currentRect;
        if (finder.currentPage < 0 || box.width <= 0)
            return;
        const middle = Qt.point(box.x + box.width / 2, box.y + box.height / 2);
        let item = pages.pageAt(finder.currentPage);
        if (item) {
            const at = pages.contentPoint(item, middle);
            if (at.y >= pages.contentY && at.y <= pages.contentY + pages.height && at.x >= pages.contentX && at.x <= pages.contentX + pages.width)
                return;
        } else {
            pages.jumpTo(finder.currentPage, -1);
            item = pages.pageAt(finder.currentPage);
            if (!item)
                return;
        }
        const at = pages.contentPoint(item, middle);
        pages.scrollTo(at.y - pages.height / 3);
        pages.scrollBy(at.x - pages.contentX - pages.width / 2, 0);
        pages.updateCurrentPage();
    }

    // PDF-06
    function openLink(link: pdfLinkArea) {
        if (link.page >= 0)
            pages.jumpTo(link.page, link.top);
        else
            linkDialog.ask(link.url);
    }

    // PDF-10
    function askPassword() {
        if (document.state !== PdfFile.NeedsPassword) {
            view.unlocking = false;
            passwordDialog.close();
            return;
        }
        if (view.unlocking && !document.passwordRejected)
            return;
        view.unlocking = false;
        passwordDialog.open();
    }

    objectName: "pdfView"
    onPlaceChanged: view.showPlace()
    actions: [
        DocumentAction {
            name: "pdfPageButton"
            shown: view.ready
            text: qsTr("%1 / %2").arg(pageState.currentPage + 1).arg(document.pageCount)
            showsText: true
            staysOnBar: true
            onTriggered: pageDialog.open()
        },
        DocumentAction {
            name: "pdfZoomOutButton"
            shown: view.ready
            text: qsTr("Zoom out")
            icon.source: "icons/magnifying-glass-minus.svg"
            enabled: pageState.renderScale > pageState.minScale
            onTriggered: view.zoomBy(1 / 1.25)
        },
        DocumentAction {
            name: "pdfScaleButton"
            shown: view.ready
            text: qsTr("%1%").arg(Math.round(pageState.renderScale * 100))
            showsText: true
            onTriggered: view.zoomTo(1)
        },
        DocumentAction {
            name: "pdfZoomInButton"
            shown: view.ready
            text: qsTr("Zoom in")
            icon.source: "icons/magnifying-glass-plus.svg"
            enabled: pageState.renderScale < pageState.maxScale
            onTriggered: view.zoomBy(1.25)
        },
        DocumentAction {
            name: "pdfFindButton"
            shown: view.ready
            text: qsTr("Find")
            icon.source: "icons/magnifying-glass.svg"
            staysOnBar: true
            onTriggered: view.openFind()
        },
        DocumentAction {
            name: "pdfFitWidthButton"
            shown: view.ready
            staysInMenu: true
            text: qsTr("Fit width")
            icon.source: "icons/arrows-out-line-horizontal.svg"
            onTriggered: view.setZoomMode(PdfViewState.FitWidth)
        },
        DocumentAction {
            name: "pdfFitPageButton"
            shown: view.ready
            staysInMenu: true
            text: qsTr("Fit page")
            icon.source: "icons/corners-in.svg"
            onTriggered: view.setZoomMode(PdfViewState.FitPage)
        },
        DocumentAction {
            name: "pdfRotateButton"
            shown: view.ready
            staysInMenu: true
            text: qsTr("Rotate")
            icon.source: "icons/arrow-clockwise.svg"
            onTriggered: view.rotate()
        },
        DocumentAction {
            name: "pdfDarkButton"
            shown: view.ready
            staysInMenu: true
            text: pageState.dark ? qsTr("Light pages") : qsTr("Dark pages")
            icon.source: "icons/moon.svg"
            onTriggered: pageState.dark = !pageState.dark
        }
    ]
    information: Component {
        GridLayout {
            columns: 2
            columnSpacing: view.maps.spacing.margin.marginBase
            rowSpacing: view.maps.spacing.margin.marginXS

            Label {
                text: qsTr("Pages")
                color: view.maps.colors.text.colorTextSecondary
            }

            Label {
                objectName: "infoPdfPages"
                text: document.pageCount
            }
        }
    }

    PdfFile {
        id: document

        workspace: view.workspace
        onStateChanged: view.askPassword()
        onRevisionChanged: view.restorePlace()
        // PDF-12
        onPageRequested: page => view.place = page
        onFindRequested: term => {
            view.findTerm = term;
            view.showPlace();
        }
    }

    Binding {
        target: document.pages
        property: "darkThumbnails"
        value: pageState.dark
    }

    PdfFinder {
        id: finder

        objectName: "pdfFinder"
        file: document
        fromPage: Math.max(0, pageState.currentPage)
        onPlaceChanged: view.showMatch()
    }

    PdfLastPlace {
        id: lastPlace

        workspace: view.workspace
        onKnownChanged: {
            if (!lastPlace.known) {
                view.restored = false;
                view.placeRevision = document.revision;
                // A request for a file that did not load is not for this one.
                view.place = -1;
                view.placeTop = -1;
                view.findTerm = "";
            }
        }
        onRestored: view.restorePlace()
        onFailed: message => view.failed(message)
    }

    Connections {
        target: pageState

        function onZoomModeChanged() {
            view.keepPlace();
        }

        function onCustomScaleChanged() {
            view.keepPlace();
        }

        function onPageRotationChanged() {
            view.keepPlace();
        }

        function onDarkChanged() {
            view.keepPlace();
        }
    }

    PdfSelection {
        id: selection

        objectName: "pdfSelection"
        file: document
    }

    PdfViewState {
        id: pageState

        objectName: "pdfViewState"
    }

    Rectangle {
        anchors.fill: parent
        color: view.maps.colors.background.colorBgLayout
    }

    ToolBar {
        id: findBar

        objectName: "pdfFindBar"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        visible: false

        RowLayout {
            anchors.fill: parent
            spacing: view.maps.spacing.margin.marginXXS

            TextField {
                id: findField

                objectName: "pdfFindField"
                placeholderText: qsTr("Find in the document")
                Layout.fillWidth: true
                onTextChanged: finder.term = findField.text
                onAccepted: finder.next()
                Keys.onEscapePressed: view.closeFind()
            }

            Label {
                objectName: "pdfFindCount"
                visible: findField.text !== ""
                variant: Label.BodySmall
                text: finder.count > 0 ? (finder.limited ? qsTr("%1 of more than %2") : qsTr("%1 of %2")).arg(finder.current + 1).arg(finder.count) : finder.running ? qsTr("Searching") : qsTr("No match")
                color: view.maps.colors.text.colorTextSecondary
            }

            IconButton {
                objectName: "pdfPreviousMatchButton"
                enabled: finder.count > 0
                text: qsTr("Previous match")
                icon.source: "icons/caret-up.svg"
                onClicked: finder.previous()
            }

            IconButton {
                objectName: "pdfNextMatchButton"
                enabled: finder.count > 0
                text: qsTr("Next match")
                icon.source: "icons/caret-down.svg"
                onClicked: finder.next()
            }

            IconButton {
                objectName: "pdfCloseFindButton"
                text: qsTr("End the search")
                icon.source: "icons/x.svg"
                onClicked: view.closeFind()
            }
        }
    }

    PdfPages {
        id: pages

        objectName: "pdfPageList"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.top: findBar.visible ? findBar.bottom : parent.top
        visible: view.ready
        focus: true
        viewState: pageState
        largestPage: document.largestPage
        model: document.pages
        onCountChanged: {
            selection.clear();
            view.restorePlace();
            view.showPlace();
        }
        onContentYChanged: view.keepPlace()
        onFirstShownChanged: document.setShownPages(pages.firstShown, pages.lastShown)
        onLastShownChanged: document.setShownPages(pages.firstShown, pages.lastShown)
        Keys.onPressed: event => {
            const line = 40;
            if (event.key === Qt.Key_PageUp)
                pages.scrollBy(0, -pages.height * 0.9);
            else if (event.key === Qt.Key_PageDown)
                pages.scrollBy(0, pages.height * 0.9);
            else if (event.key === Qt.Key_Home)
                view.goToPage(0);
            else if (event.key === Qt.Key_End)
                view.goToPage(pages.count - 1);
            else if (event.key === Qt.Key_Up)
                pages.scrollBy(0, -line);
            else if (event.key === Qt.Key_Down)
                pages.scrollBy(0, line);
            else if (event.key === Qt.Key_Left)
                pages.scrollBy(-line, 0);
            else if (event.key === Qt.Key_Right)
                pages.scrollBy(line, 0);
            else
                return;
            event.accepted = true;
        }

        delegate: PdfPage {
            id: pageItem

            objectName: "pdfPage"
            width: pages.columnWidth
            viewState: pageState
            column: pages
            // It reads the revision, so that a new load gives new URLs.
            source: document.revision >= 0 ? document.imageSource(pageItem.index, Qt.rect(0, 0, 0, 0), pageState.dark) : ""
            needsDetail: document.isOverLimit(Qt.size(pageItem.pointSize.width * pageState.renderScale * Screen.devicePixelRatio, pageItem.pointSize.height * pageState.renderScale * Screen.devicePixelRatio))
            detailSource: pageItem.needsDetail && pageItem.detailRegion.width > 0 && document.revision >= 0 ? document.imageSource(pageItem.index, pageItem.detailRegion, pageState.dark) : ""
            selectionBounds: selection.page === pageItem.index ? selection.bounds : []
            onSelectRequested: (from, to) => selection.select(pageItem.index, from, to)
            onWordRequested: at => selection.selectWord(pageItem.index, at)
            onLinkActivated: link => view.openLink(link)
            onTapped: {
                selection.clear();
                pages.forceActiveFocus();
            }
            Component.onDestruction: document.dropPage(pageItem.index)
        }
    }

    // A file that does not open, or that needs a password.
    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * view.maps.spacing.margin.marginBase, 400)
        visible: view.problemShown || document.state === PdfFile.NeedsPassword
        spacing: view.maps.spacing.margin.marginSM

        Label {
            objectName: "pdfProblem"
            text: document.state === PdfFile.NeedsPassword ? qsTr("This file is protected by a password.") : document.state === PdfFile.Unsupported ? qsTr("This file uses a protection that the app does not open.") : qsTr("This file is damaged, or it is not a PDF file.")
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            Layout.fillWidth: true
        }

        Button {
            objectName: "pdfUnlockButton"
            visible: document.state === PdfFile.NeedsPassword
            text: qsTr("Enter password")
            Layout.alignment: Qt.AlignHCenter
            onClicked: passwordDialog.open()
        }
    }

    PdfPasswordDialog {
        id: passwordDialog

        objectName: "pdfPasswordDialog"
        rejected: document.passwordRejected
        onAccepted: {
            view.unlocking = true;
            document.unlock(passwordDialog.password);
        }
    }

    PdfLinkDialog {
        id: linkDialog

        objectName: "pdfLinkDialog"
    }

    AdaptiveDialog {
        id: pageDialog

        objectName: "pdfPageDialog"
        title: qsTr("Go to page")
        acceptText: qsTr("Go")
        acceptEnabled: pageField.acceptableInput
        onOpenedChanged: {
            if (pageDialog.opened) {
                pageField.text = String(pageState.currentPage + 1);
                pageField.selectAll();
                pageField.forceActiveFocus();
            }
        }
        onAccepted: view.goToPage(Number(pageField.text) - 1)

        TextField {
            id: pageField

            objectName: "pdfPageField"
            inputMethodHints: Qt.ImhDigitsOnly
            validator: IntValidator {
                bottom: 1
                top: Math.max(1, document.pageCount)
            }
            Layout.fillWidth: true
            onAccepted: pageDialog.accept()
        }
    }

    Shortcut {
        sequences: [StandardKey.Find]
        enabled: view.visible && view.ready
        onActivated: view.openFind()
    }

    Shortcut {
        sequences: [StandardKey.FindNext]
        enabled: view.visible && finder.count > 0
        onActivated: finder.next()
    }

    Shortcut {
        sequences: [StandardKey.FindPrevious]
        enabled: view.visible && finder.count > 0
        onActivated: finder.previous()
    }

    Shortcut {
        // The key of "+" without Shift on a US keyboard.
        sequences: [StandardKey.ZoomIn, "Ctrl+="]
        enabled: view.visible && view.ready
        onActivated: view.zoomBy(1.25)
    }

    Shortcut {
        sequences: [StandardKey.ZoomOut]
        enabled: view.visible && view.ready
        onActivated: view.zoomBy(1 / 1.25)
    }

    Shortcut {
        sequence: "Ctrl+0"
        enabled: view.visible && view.ready
        onActivated: view.setZoomMode(PdfViewState.FitWidth)
    }

    Shortcut {
        sequence: "Ctrl+1"
        enabled: view.visible && view.ready
        onActivated: view.zoomTo(1)
    }

    // PDF-05
    Shortcut {
        sequences: [StandardKey.Copy]
        enabled: view.visible && selection.text !== ""
        onActivated: selection.copy()
    }
}
