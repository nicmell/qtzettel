pragma ComponentBehavior: Bound

import QtQuick
import QtUiLib.Theme

// One page of the column: a sheet of its size, its image, a second image of
// the part in view when the first one is over the limits, the selection and
// the links. It turns with the view. After PageDelegate.qml of qpdf-reader.
Item {
    id: page

    required property int index
    // In points.
    final required property size pointSize
    required property list<pdfLinkArea> links
    // PDF-07: the matches of the find on this page.
    required property list<pdfMark> marks
    required property PdfViewState viewState
    // The column, for the part of the page in view.
    required property Flickable column
    // The image of the whole page.
    required property url source
    // PDF-02: true when an image of the whole page at its size is over the
    // limits of a page image.
    required property bool needsDetail
    // The image of detailRegion, or an empty URL.
    property url detailSource
    // The rectangles of the selection on this page, in points.
    property list<rect> selectionBounds
    readonly property real pixelsPerPoint: page.viewState.renderScale
    readonly property MapTokens maps: Theme.maps as MapTokens
    // The size of the image, which holds still during a pinch.
    property size imageSize
    // The part of the page in view, in fractions of its size: the one that
    // detailSource asks for, and the one that shows.
    property rect detailRegion
    property rect shownDetailRegion

    // In points of the page.
    signal selectRequested(from: point, to: point)
    signal wordRequested(at: point)
    signal linkActivated(link: pdfLinkArea)
    // A tap on the page outside its links.
    signal tapped

    function updateDetailRegion() {
        const a = content.mapFromItem(page.column, 0, 0);
        const b = content.mapFromItem(page.column, page.column.width, page.column.height);
        const left = Math.max(0, Math.min(a.x, b.x));
        const right = Math.min(content.width, Math.max(a.x, b.x));
        const top = Math.max(0, Math.min(a.y, b.y));
        const bottom = Math.min(content.height, Math.max(a.y, b.y));
        page.detailRegion = !page.needsDetail || right <= left || bottom <= top ? Qt.rect(0, 0, 0, 0) : Qt.rect(left / content.width, top / content.height, (right - left) / content.width, (bottom - top) / content.height);
    }

    function toPoints(position: point): point {
        return Qt.point(position.x / page.pixelsPerPoint, position.y / page.pixelsPerPoint);
    }

    // The index of the link at `point`, in points, or -1.
    function linkAt(point: point): int {
        for (let index = 0; index < page.links.length; ++index) {
            const rect = page.links[index].rect;
            if (point.x >= rect.x && point.x <= rect.x + rect.width && point.y >= rect.y && point.y <= rect.y + rect.height)
                return index;
        }
        return -1;
    }

    function tapAt(position: point) {
        const link = page.linkAt(page.toPoints(position));
        if (link >= 0)
            page.linkActivated(page.links[link]);
        else
            page.tapped();
    }

    height: page.viewState.sideways ? content.width : content.height
    onNeedsDetailChanged: detailTimer.restart()
    onPixelsPerPointChanged: detailTimer.restart()
    Component.onCompleted: detailTimer.restart()

    Binding on imageSize {
        when: !page.viewState.pinching
        value: Qt.size(content.width, content.height)
        restoreMode: Binding.RestoreNone
    }

    Timer {
        id: detailTimer

        interval: 120
        onTriggered: page.updateDetailRegion()
    }

    Connections {
        target: page.column
        enabled: page.needsDetail

        function onContentXChanged() {
            detailTimer.restart();
        }

        function onContentYChanged() {
            detailTimer.restart();
        }

        function onWidthChanged() {
            detailTimer.restart();
        }

        function onHeightChanged() {
            detailTimer.restart();
        }
    }

    Connections {
        target: page.viewState

        function onPageRotationChanged() {
            detailTimer.restart();
        }
    }

    Item {
        id: content

        objectName: "pdfPageContent"
        anchors.centerIn: parent
        width: page.pointSize.width * page.pixelsPerPoint
        height: page.pointSize.height * page.pixelsPerPoint
        rotation: page.viewState.pageRotation

        // PDF-02: a page that is not ready is a sheet of its size.
        Rectangle {
            anchors.fill: parent
            color: page.viewState.dark ? "black" : "white"
        }

        Image {
            objectName: "pdfPageImage"
            anchors.fill: parent
            source: page.source
            sourceSize: page.imageSize
            cache: false
            asynchronous: true
            retainWhileLoading: true
            smooth: true
        }

        Image {
            id: detail

            visible: page.needsDetail && detail.status === Image.Ready && !page.viewState.pinching
            x: page.shownDetailRegion.x * content.width
            y: page.shownDetailRegion.y * content.height
            width: page.shownDetailRegion.width * content.width
            height: page.shownDetailRegion.height * content.height
            source: page.detailSource
            sourceSize: Qt.size(page.detailRegion.width * content.width, page.detailRegion.height * content.height)
            cache: false
            asynchronous: true
            retainWhileLoading: true
            onStatusChanged: {
                if (detail.status === Image.Ready)
                    page.shownDetailRegion = page.detailRegion;
            }
        }

        Repeater {
            model: page.marks

            delegate: Rectangle {
                required property pdfMark modelData

                x: modelData.rect.x * page.pixelsPerPoint
                y: modelData.rect.y * page.pixelsPerPoint
                width: modelData.rect.width * page.pixelsPerPoint
                height: modelData.rect.height * page.pixelsPerPoint
                color: modelData.current ? page.maps.colors.primary.colorPrimary : page.maps.colors.status.colorWarning
                opacity: modelData.current ? 0.5 : 0.35
            }
        }

        Repeater {
            model: page.selectionBounds

            delegate: Rectangle {
                required property rect modelData

                x: modelData.x * page.pixelsPerPoint
                y: modelData.y * page.pixelsPerPoint
                width: modelData.width * page.pixelsPerPoint
                height: modelData.height * page.pixelsPerPoint
                color: page.maps.colors.primary.colorPrimary
                opacity: 0.35
            }
        }

        Repeater {
            model: page.links

            delegate: Item {
                required property pdfLinkArea modelData

                x: modelData.rect.x * page.pixelsPerPoint
                y: modelData.rect.y * page.pixelsPerPoint
                width: modelData.rect.width * page.pixelsPerPoint
                height: modelData.rect.height * page.pixelsPerPoint

                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }
            }
        }

        // PDF-05: a drag selects with a mouse. On a touch screen the column
        // takes the drag and scrolls.
        DragHandler {
            id: drag

            target: null
            acceptedDevices: PointerDevice.Mouse
            acceptedButtons: Qt.LeftButton
            onCentroidChanged: {
                if (drag.active)
                    page.selectRequested(page.toPoints(drag.centroid.pressPosition), page.toPoints(drag.centroid.position));
            }
        }

        TapHandler {
            onTapped: eventPoint => page.tapAt(eventPoint.position)
        }

        // PDF-05: on a touch screen, a long-press selects a word.
        TapHandler {
            id: hold

            acceptedDevices: PointerDevice.TouchScreen
            onLongPressed: page.wordRequested(page.toPoints(hold.point.position))
        }
    }
}
