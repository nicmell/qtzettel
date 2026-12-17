pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// PDF-01 to PDF-06 and PDF-10: the open PDF file, in one column of pages.
DocumentView {
    id: view

    readonly property MapTokens maps: Theme.maps as MapTokens
    readonly property bool ready: document.state === PdfFile.Ready
    readonly property bool problemShown: document.state === PdfFile.Broken || document.state === PdfFile.Unsupported
    readonly property point center: Qt.point(pages.width / 2, pages.height / 2)
    // True from a password of the user until the answer of its load.
    property bool unlocking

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

    // The place that the shell asked for, once the pages are there.
    function showPlace() {
        if (view.place < 0 || pages.count === 0)
            return;
        pages.jumpTo(Math.min(view.place, pages.count - 1), -1);
        view.place = -1;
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
            staysOnBar: true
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
            staysOnBar: true
            enabled: pageState.renderScale < pageState.maxScale
            onTriggered: view.zoomBy(1.25)
        },
        DocumentAction {
            name: "pdfFitWidthButton"
            shown: view.ready
            text: qsTr("Fit width")
            icon.source: "icons/arrows-out-line-horizontal.svg"
            onTriggered: view.setZoomMode(PdfViewState.FitWidth)
        },
        DocumentAction {
            name: "pdfFitPageButton"
            shown: view.ready
            text: qsTr("Fit page")
            icon.source: "icons/corners-in.svg"
            onTriggered: view.setZoomMode(PdfViewState.FitPage)
        },
        DocumentAction {
            name: "pdfRotateButton"
            shown: view.ready
            text: qsTr("Rotate")
            icon.source: "icons/arrow-clockwise.svg"
            onTriggered: view.rotate()
        },
        DocumentAction {
            name: "pdfDarkButton"
            shown: view.ready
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

    PdfPages {
        id: pages

        objectName: "pdfPageList"
        anchors.fill: parent
        visible: view.ready
        focus: true
        viewState: pageState
        largestPage: document.largestPage
        model: document.pages
        onCountChanged: {
            selection.clear();
            view.showPlace();
        }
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
        sequences: [StandardKey.ZoomIn]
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
