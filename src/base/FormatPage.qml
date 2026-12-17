import QtUiLib

// A page that a format opens over the panes, such as the snippets.
Page {
    final required property Workspace workspace

    signal closeRequested
    signal failed(message: string)
}
