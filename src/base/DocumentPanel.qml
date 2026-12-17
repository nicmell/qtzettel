import QtQuick

// A tab of the right panel for the documents of a format.
Item {
    final required property Workspace workspace
    // The view of the open document, or null.
    final required property DocumentView view

    // NAV-27: a place of the document to show.
    signal placeRequested(place: int)
    // The panel opened another document.
    signal navigated
    signal failed(message: string)
}
