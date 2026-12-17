import QtQuick

// The state of the view of a PDF file, which its parts share. After
// ViewState.qml of qpdf-reader.
QtObject {
    id: state

    enum ZoomMode {
        FitWidth,
        FitPage,
        Custom
    }

    final property int zoomMode: PdfViewState.FitWidth
    final property real customScale: 1
    // PdfPages sets them from its size and the largest page.
    final property real fitWidthScale: 1
    final property real fitPageScale: 1
    final readonly property real minScale: 0.25
    final readonly property real maxScale: 5
    // Pixels of the view for each point of a page: the one scale of the
    // images and of the marks on them.
    final readonly property real renderScale: state.clampScale(state.zoomMode === PdfViewState.FitWidth ? state.fitWidthScale : state.zoomMode === PdfViewState.FitPage ? state.fitPageScale : state.customScale)
    // PDF-04: clockwise, in degrees.
    final property int pageRotation: 0
    final readonly property bool sideways: state.pageRotation % 180 !== 0
    // True during a pinch: the images stretch, and render again at its end.
    final property bool pinching: false
    // PDF-04: the colors of the pages are inverted.
    final property bool dark: false
    // From 0, or -1 with no page.
    final property int currentPage: -1

    function clampScale(scale: real): real {
        return Math.min(state.maxScale, Math.max(state.minScale, scale));
    }
}
