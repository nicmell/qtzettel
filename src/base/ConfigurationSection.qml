import QtQuick.Layouts

// The items of the configuration page for a format, in two columns: a label
// and its control.
GridLayout {
    final required property AppConfiguration configuration

    // A page of the format to push, such as a FormatPage.
    signal pageRequested(page: url)
}
