import QtUiLib

// An action of the bar of a document. Under 600 px, and when the bar has no
// room for each action next to the title, the bar shows only the actions that
// stay on it, and its menu holds the others.
Action {
    // The object name of its button on the bar. Its item in the menu has the
    // object name `<name>MenuItem`.
    final property string name
    final property bool staysOnBar: false
    // The action has no button on the bar, and its menu holds it at any width.
    final property bool staysInMenu: false
    // Its button shows the text, such as a scale, and no icon.
    final property bool showsText: false
    // False: neither the bar nor its menu shows the action.
    final property bool shown: true
}
