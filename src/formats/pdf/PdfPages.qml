pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib
import QtUiLib.Theme

// PDF-01 and PDF-03: the pages of a PDF file in one column, with the zoom, the
// fit and the rotation of the view. The delegate is a PdfPage. After
// PageView.qml of qpdf-reader.
ListView {
    id: list

    required property PdfViewState viewState
    // The widest width and the tallest height of the pages, in points.
    required property size largestPage
    readonly property MapTokens maps: Theme.maps as MapTokens
    readonly property real gap: list.maps.spacing.margin.marginBase
    // The largest page as the view turns it. A US Letter page until the file
    // gives its sizes.
    readonly property size turnedLargest: {
        const size = list.largestPage.width > 0 && list.largestPage.height > 0 ? list.largestPage : Qt.size(612, 792);
        return list.viewState.sideways ? Qt.size(size.height, size.width) : size;
    }
    // Each page is centered in a column this wide, so that a page wider than
    // the view scrolls.
    readonly property real columnWidth: Math.max(list.width - 2 * list.gap, list.turnedLargest.width * list.viewState.renderScale)
    // The size of the view that the fit scales use. Only fitToSize() changes
    // it.
    property size fitSize
    // The page and its point, in points, that holdPoint() keeps for
    // moveHeld().
    property int heldPage: -1
    property point heldPoint
    // The page of the last jump, while it is in view and nobody scrolled
    // since: the current page, also when the next page holds the middle of
    // the view. Else -1.
    property int jumpedPage: -1
    // The pages in view, or -1.
    property int firstShown: -1
    property int lastShown: -1

    // Shows `page` at the top of the view. `top` is a place on the page in
    // points from its top, or -1 for its top.
    function jumpTo(page: int, top: real) {
        if (page < 0 || page >= list.count)
            return;
        // The first call makes the pages near `page` at estimated places. The
        // second one takes the real place of `page`.
        list.positionViewAtIndex(page, ListView.Beginning);
        list.positionViewAtIndex(page, ListView.Beginning);
        const item = list.pageAt(page);
        if (item && top >= 0) {
            // On a turned page the line at `top` is upright: its upper end.
            const start = list.contentPoint(item, Qt.point(0, top));
            const end = list.contentPoint(item, Qt.point(item.pointSize.width, top));
            list.scrollTo(Math.min(start.y, end.y));
        }
        list.jumpedPage = page;
        list.updateCurrentPage();
    }

    // Shows `page` with the part `offset`, from 0 to 1, of its height above
    // the top of the view.
    function showPart(page: int, offset: real) {
        list.jumpTo(page, -1);
        const item = list.pageAt(page);
        if (item)
            list.scrollTo(item.y + offset * item.height);
        list.updateCurrentPage();
    }

    // The page at the top of the view, or -1.
    function topPage(): int {
        let index = list.indexAt(list.contentX + list.width / 2, list.contentY + 1);
        if (index < 0)
            index = list.indexAt(list.contentX + list.width / 2, list.contentY + 1 + list.spacing);
        return index;
    }

    // The part of the height of topPage() above the top of the view, from 0
    // to 1.
    function topOffset(): real {
        const item = list.pageAt(list.topPage());
        return item && item.height > 0 ? Math.max(0, Math.min(1, (list.contentY - item.y) / item.height)) : 0;
    }

    function pageAt(index: int): PdfPage {
        const item = list.itemAtIndex(index);
        // A cast runs only on an item: the type of a cast to a QML type that
        // has no object yet has no QMetaObject (UBSan, 2026-12-17).
        return item ? item as PdfPage : null;
    }

    // The place of `point`, in points of `item`, in the content of the column.
    function contentPoint(item: PdfPage, point: point): point {
        const scale = list.viewState.renderScale;
        const dx = point.x * scale - item.pointSize.width * scale / 2;
        const dy = point.y * scale - item.pointSize.height * scale / 2;
        const turn = list.viewState.pageRotation;
        const x = turn === 90 ? -dy : turn === 180 ? -dx : turn === 270 ? dy : dx;
        const y = turn === 90 ? dx : turn === 180 ? -dy : turn === 270 ? -dx : dy;
        return Qt.point(item.x + item.width / 2 + x, item.y + item.height / 2 + y);
    }

    // The point of `item`, in points, at `position` in the content of the
    // column.
    function pagePoint(item: PdfPage, position: point): point {
        const scale = list.viewState.renderScale;
        const x = position.x - item.x - item.width / 2;
        const y = position.y - item.y - item.height / 2;
        const turn = list.viewState.pageRotation;
        const dx = turn === 90 ? y : turn === 180 ? -x : turn === 270 ? -y : x;
        const dy = turn === 90 ? -x : turn === 180 ? -y : turn === 270 ? x : y;
        return Qt.point((dx + item.pointSize.width * scale / 2) / scale, (dy + item.pointSize.height * scale / 2) / scale);
    }

    // Zooms to `scale` and keeps the content under `point`, in the
    // coordinates of the column, in place.
    function zoomAround(scale: real, point: point) {
        list.holdPoint(point);
        list.viewState.customScale = Math.min(list.viewState.maxScale, Math.max(list.viewState.minScale, scale));
        list.viewState.zoomMode = PdfViewState.Custom;
        list.moveHeld(point);
    }

    function fitToSize() {
        if (list.fitSize.width === list.width && list.fitSize.height === list.height)
            return;
        list.holdPoint(Qt.point(list.fitSize.width / 2, list.fitSize.height / 2));
        list.fitSize = Qt.size(list.width, list.height);
        list.moveHeld(Qt.point(list.width / 2, list.height / 2));
    }

    function setZoomMode(mode: int) {
        const center = Qt.point(list.width / 2, list.height / 2);
        list.holdPoint(center);
        list.viewState.zoomMode = mode;
        list.moveHeld(center);
    }

    // PDF-04
    function rotate() {
        const center = Qt.point(list.width / 2, list.height / 2);
        list.holdPoint(center);
        list.viewState.pageRotation = (list.viewState.pageRotation + 90) % 360;
        list.moveHeld(center);
    }

    // Keeps the point of the page under `from`, in the coordinates of the
    // column, before a change of the layout of the pages.
    function holdPoint(from: point) {
        const x = list.contentX + from.x;
        const y = list.contentY + from.y;
        let index = list.indexAt(x, y);
        if (index < 0)
            index = list.indexAt(x, y + list.spacing);
        if (index < 0)
            index = list.viewState.currentPage;
        const item = list.pageAt(index);
        list.heldPage = item ? index : -1;
        if (item)
            list.heldPoint = list.pagePoint(item, Qt.point(x, y));
    }

    // Moves the point that holdPoint() kept under `to`, in the coordinates of
    // the column, after the change of the layout.
    function moveHeld(to: point) {
        const index = list.heldPage;
        list.heldPage = -1;
        if (index >= 0) {
            list.forceLayout();
            if (!list.pageAt(index))
                list.positionViewAtIndex(index, ListView.Beginning);
            const item = list.pageAt(index);
            if (item) {
                const after = list.contentPoint(item, list.heldPoint);
                list.contentX = Math.max(list.originX - list.leftMargin, Math.min(list.originX + list.contentWidth + list.rightMargin - list.width, after.x - to.x));
                list.scrollTo(after.y - to.y);
            }
        }
        list.updateCurrentPage();
    }

    function updateCurrentPage() {
        list.updateShown();
        if (list.count === 0) {
            list.viewState.currentPage = -1;
            return;
        }
        if (list.jumpedPage >= 0 && list.jumpedPage < list.count && list.jumpedPage >= list.firstShown && list.jumpedPage <= list.lastShown) {
            list.viewState.currentPage = list.jumpedPage;
            return;
        }
        list.jumpedPage = -1;
        const x = list.contentX + list.width / 2;
        const y = list.contentY + list.height / 2;
        let index = list.indexAt(x, y);
        if (index < 0)
            index = list.indexAt(x, y + list.spacing);
        if (index >= 0)
            list.viewState.currentPage = index;
        else if (list.viewState.currentPage < 0 || list.viewState.currentPage >= list.count)
            list.viewState.currentPage = 0;
    }

    function updateShown() {
        if (list.count === 0) {
            list.firstShown = -1;
            list.lastShown = -1;
            return;
        }
        const x = list.contentX + list.width / 2;
        const top = list.contentY + 1;
        const bottom = list.contentY + list.height - 1;
        let first = list.indexAt(x, top);
        if (first < 0)
            first = list.indexAt(x, top + list.spacing);
        let last = list.indexAt(x, bottom);
        if (last < 0)
            last = list.indexAt(x, bottom - list.spacing);
        list.firstShown = first >= 0 ? first : 0;
        list.lastShown = last >= 0 ? last : list.count - 1;
    }

    function scrollTo(y: real) {
        list.jumpedPage = -1;
        const top = list.originY - list.topMargin;
        const bottom = list.originY + list.contentHeight + list.bottomMargin - list.height;
        list.contentY = Math.max(top, Math.min(bottom, y));
    }

    function scrollBy(dx: real, dy: real) {
        const left = list.originX - list.leftMargin;
        const right = list.originX + list.contentWidth + list.rightMargin - list.width;
        list.contentX = Math.max(left, Math.min(right, list.contentX + dx));
        list.scrollTo(list.contentY + dy);
    }

    leftMargin: list.gap
    rightMargin: list.gap
    topMargin: list.gap
    bottomMargin: list.gap
    spacing: list.gap
    clip: true
    contentWidth: list.columnWidth
    flickableDirection: Flickable.AutoFlickIfNeeded
    boundsBehavior: Flickable.StopAtBounds
    // PDF-05: a mouse drag selects text, and a finger drag scrolls.
    acceptedButtons: Qt.NoButton
    keyNavigationEnabled: false
    cacheBuffer: Math.max(0, list.height)
    onWidthChanged: list.fitToSize()
    onHeightChanged: list.fitToSize()
    // A jump sets jumpedPage after its scroll. A drag of the scroll bar moves
    // the column with no movementStarted().
    onContentYChanged: {
        list.jumpedPage = -1;
        list.updateCurrentPage();
    }
    onMovementStarted: list.jumpedPage = -1
    onCountChanged: list.updateCurrentPage()
    Component.onCompleted: list.fitToSize()

    Binding {
        target: list.viewState
        property: "fitWidthScale"
        value: Math.max(0.05, (list.fitSize.width - 2 * list.gap) / list.turnedLargest.width)
    }

    Binding {
        target: list.viewState
        property: "fitPageScale"
        value: Math.max(0.05, Math.min((list.fitSize.width - 2 * list.gap) / list.turnedLargest.width, (list.fitSize.height - 2 * list.gap) / list.turnedLargest.height))
    }

    Connections {
        target: list.Window.window

        // A new layout moves pages under the middle of the view without a
        // change of contentY.
        function onAfterAnimating() {
            list.updateCurrentPage();
        }
    }

    // PDF-03. The handlers of a Flickable move with its content, and scene
    // positions hold still.
    PinchHandler {
        id: pinch

        property real startScale: 1

        target: null
        onActiveChanged: {
            list.viewState.pinching = pinch.active;
            if (pinch.active)
                pinch.startScale = list.viewState.renderScale;
        }
        onActiveScaleChanged: {
            if (pinch.active)
                list.zoomAround(pinch.startScale * pinch.activeScale, list.mapFromItem(list.Window.contentItem, pinch.centroid.scenePosition));
        }
    }

    WheelHandler {
        target: null
        acceptedModifiers: Qt.ControlModifier
        onWheel: event => list.zoomAround(list.viewState.renderScale * Math.pow(1.25, event.angleDelta.y / 120), Qt.point(event.x - list.contentX, event.y - list.contentY))
    }

    ScrollBar.vertical: ScrollBar {}
    ScrollBar.horizontal: ScrollBar {}
}
