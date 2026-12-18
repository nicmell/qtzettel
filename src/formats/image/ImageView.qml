pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtUiLib
import QtUiLib.Theme
import QtZettel.Base

// IMG-01 to IMG-05: the open image, with zoom, fit and rotation.
DocumentView {
    id: view

    readonly property MapTokens maps: Theme.maps as MapTokens
    // The zoom while the image does not fit the window.
    property real zoom: 1
    property bool fits: true
    // IMG-03: quarter turns to the right. The file does not change.
    property int turns: 0
    // Empty, then the URL again: an Image loads the same URL only after an
    // empty one.
    property url shownUrl
    // The size that a vector image draws at, in logical pixels.
    property size vectorSize
    readonly property size turnedSize: view.turns % 2 === 0 ? file.size : Qt.size(file.size.height, file.size.width)
    readonly property real fitZoom: view.turnedSize.width > 0 && view.turnedSize.height > 0 ? Math.min(view.maxZoom, flick.width / view.turnedSize.width, flick.height / view.turnedSize.height) : 1
    readonly property real minZoom: Math.min(view.fitZoom, 0.1)
    readonly property real maxZoom: 8
    readonly property real shownZoom: view.fits ? view.fitZoom : view.zoom
    // The status of the Image of the file.
    property int imageStatus: Image.Null
    // IMG-04
    property bool paused
    readonly property bool problemShown: file.kind === ImageFile.Broken || view.imageStatus === Image.Error
    readonly property point center: Qt.point(flick.width / 2, flick.height / 2)

    // Zooms to `zoom` and keeps the pixel under `point`, in the coordinates of
    // the view, in place.
    function zoomAt(zoom: real, point: point) {
        const anchor = view.anchorAt(point);
        view.zoom = Math.max(view.minZoom, Math.min(view.maxZoom, zoom));
        view.fits = false;
        view.moveAnchor(anchor, point);
    }

    function fitToWindow() {
        const anchor = view.anchorAt(view.center);
        view.fits = true;
        view.moveAnchor(anchor, view.center);
    }

    function rotate() {
        const anchor = view.anchorAt(view.center);
        view.turns = (view.turns + 1) % 4;
        view.moveAnchor(anchor, view.center);
    }

    // The place of the pixel under `point`, as a part of the width and of the
    // height of the image. With moveAnchor(), after keepPoint() in
    // PageView.qml of qpdf-reader.
    function anchorAt(point: point): point {
        if (frame.width <= 0 || frame.height <= 0)
            return Qt.point(0.5, 0.5);
        return Qt.point((flick.contentX + point.x - frame.x) / frame.width, (flick.contentY + point.y - frame.y) / frame.height);
    }

    // Scrolls the pixel at `anchor` under `point`, in the coordinates of the
    // view.
    function moveAnchor(anchor: point, point: point) {
        flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, frame.x + anchor.x * frame.width - point.x));
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, frame.y + anchor.y * frame.height - point.y));
    }

    function drawVector() {
        const most = 4096 / Screen.devicePixelRatio;
        view.vectorSize = Qt.size(Math.min(Math.ceil(file.size.width * view.shownZoom), most), Math.min(Math.ceil(file.size.height * view.shownZoom), most));
    }

    objectName: "imageView"
    onShownZoomChanged: {
        if (file.kind === ImageFile.Vector)
            redraw.restart();
    }
    actions: [
        DocumentAction {
            name: "imageZoomOutButton"
            shown: !view.problemShown
            text: qsTr("Zoom out")
            icon.source: "icons/magnifying-glass-minus.svg"
            staysOnBar: true
            enabled: view.shownZoom > view.minZoom
            onTriggered: view.zoomAt(view.shownZoom / 1.25, view.center)
        },
        DocumentAction {
            name: "imageScaleButton"
            shown: !view.problemShown
            text: qsTr("%1%").arg(Math.round(view.shownZoom * 100))
            showsText: true
            onTriggered: view.zoomAt(1, view.center)
        },
        DocumentAction {
            name: "imageZoomInButton"
            shown: !view.problemShown
            text: qsTr("Zoom in")
            icon.source: "icons/magnifying-glass-plus.svg"
            staysOnBar: true
            enabled: view.shownZoom < view.maxZoom
            onTriggered: view.zoomAt(view.shownZoom * 1.25, view.center)
        },
        DocumentAction {
            name: "imageFitButton"
            shown: !view.problemShown
            text: qsTr("Fit to window")
            icon.source: "icons/corners-in.svg"
            onTriggered: view.fitToWindow()
        },
        DocumentAction {
            name: "imageRotateButton"
            shown: !view.problemShown
            text: qsTr("Rotate")
            icon.source: "icons/arrow-clockwise.svg"
            onTriggered: view.rotate()
        }
    ]
    information: Component {
        GridLayout {
            columns: 2
            columnSpacing: view.maps.spacing.margin.marginBase
            rowSpacing: view.maps.spacing.margin.marginXS

            Label {
                text: qsTr("Dimensions")
                color: view.maps.colors.text.colorTextSecondary
            }

            Label {
                objectName: "infoImageSize"
                // An image that still reads has the size -1 × -1.
                text: file.size.width < 0 ? "" : qsTr("%1 × %2 pixels").arg(file.size.width).arg(file.size.height)
            }
        }
    }

    ImageFile {
        id: file

        workspace: view.workspace
        onFailed: message => view.failed(message)
        onChanged: {
            view.turns = 0;
            view.fits = true;
            view.paused = false;
            view.shownUrl = "";
            view.shownUrl = file.url;
            view.drawVector();
        }
    }

    Timer {
        id: redraw

        interval: 150
        onTriggered: view.drawVector()
    }

    Rectangle {
        anchors.fill: parent
        color: view.maps.colors.background.colorBgLayout
    }

    Flickable {
        id: flick

        objectName: "imageFlickable"
        anchors.fill: parent
        visible: !view.problemShown
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        contentWidth: Math.max(flick.width, frame.width)
        contentHeight: Math.max(flick.height, frame.height)

        Item {
            id: frame

            x: (flick.contentWidth - frame.width) / 2
            y: (flick.contentHeight - frame.height) / 2
            width: view.turnedSize.width * view.shownZoom
            height: view.turnedSize.height * view.shownZoom

            Loader {
                id: loader

                anchors.centerIn: parent
                width: file.size.width * view.shownZoom
                height: file.size.height * view.shownZoom
                rotation: view.turns * 90
                sourceComponent: file.kind === ImageFile.Animated ? animatedImage : file.kind === ImageFile.Vector ? vectorImage : file.kind === ImageFile.Still ? stillImage : null
            }

            // IMG-04
            TapHandler {
                enabled: file.kind === ImageFile.Animated
                onTapped: view.paused = !view.paused
            }
        }

        // The handlers of a Flickable move with its content: a point of the
        // view is the point of the event less the scroll.
        WheelHandler {
            target: null
            acceptedDevices: PointerDevice.Mouse
            onWheel: event => view.zoomAt(view.shownZoom * Math.pow(1.25, event.angleDelta.y / 120), Qt.point(event.x - flick.contentX, event.y - flick.contentY))
        }

        PinchHandler {
            id: pinch

            property real startZoom: 1

            target: null
            onActiveChanged: {
                if (pinch.active)
                    pinch.startZoom = view.shownZoom;
            }
            onActiveScaleChanged: {
                if (pinch.active)
                    view.zoomAt(pinch.startZoom * pinch.activeScale, Qt.point(pinch.centroid.position.x - flick.contentX, pinch.centroid.position.y - flick.contentY));
            }
        }
    }

    // IMG-05, and a file that is not an image.
    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width - 2 * view.maps.spacing.margin.marginBase, 400)
        visible: view.problemShown
        spacing: view.maps.spacing.margin.marginSM

        Label {
            objectName: "imageProblem"
            text: file.problem
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            Layout.fillWidth: true
        }

        Button {
            objectName: "imageShowInFolderButton"
            visible: file.tooLarge
            text: qsTr("Show in Finder")
            Layout.alignment: Qt.AlignHCenter
            onClicked: file.showInFolder()
        }
    }

    Shortcut {
        // The key of "+" without Shift on a US keyboard.
        sequences: [StandardKey.ZoomIn, "Ctrl+="]
        enabled: view.visible
        onActivated: view.zoomAt(view.shownZoom * 1.25, view.center)
    }

    Shortcut {
        sequences: [StandardKey.ZoomOut]
        enabled: view.visible
        onActivated: view.zoomAt(view.shownZoom / 1.25, view.center)
    }

    Shortcut {
        sequence: "Ctrl+0"
        enabled: view.visible
        onActivated: view.fitToWindow()
    }

    Shortcut {
        sequence: "Ctrl+1"
        enabled: view.visible
        onActivated: view.zoomAt(1, view.center)
    }

    Component {
        id: stillImage

        Image {
            id: still

            objectName: "imageItem"
            source: view.shownUrl
            cache: false
            asynchronous: true
            autoTransform: true
            smooth: true
            mipmap: true
            sourceSize: Qt.size(4096, 4096)
            onStatusChanged: view.imageStatus = still.status
            Component.onDestruction: view.imageStatus = Image.Null
        }
    }

    Component {
        id: vectorImage

        Image {
            id: vector

            objectName: "imageItem"
            source: view.shownUrl
            cache: false
            asynchronous: true
            smooth: true
            sourceSize: view.vectorSize
            onStatusChanged: view.imageStatus = vector.status
            Component.onDestruction: view.imageStatus = Image.Null
        }
    }

    Component {
        id: animatedImage

        AnimatedImage {
            id: animated

            objectName: "imageItem"
            source: view.shownUrl
            cache: false
            smooth: true
            paused: view.paused
            onStatusChanged: view.imageStatus = animated.status
            Component.onDestruction: view.imageStatus = Image.Null
        }
    }
}
