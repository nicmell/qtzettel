import QtQuick

// The view of the documents of a format. DocumentPane loads it by its URL, and
// keeps it for each next document of the same format.
FocusScope {
    final required property Workspace workspace
    final required property AppConfiguration configuration
    // The text next to the title, such as "Saved".
    final property string status
    // The shell writes the place to show: a line, a page. The view goes there,
    // then sets -1 again.
    final property int place: -1
    // EDIT-14: the view takes the whole window.
    final property bool coversWindow: false
    final property list<DocumentAction> actions
    // Rows for the information dialog, under the ones of the file.
    final property Component information: null

    signal failed(message: string)
    signal notified(message: string)
    // LINK-05: the view opened a folder.
    signal folderShown
}
