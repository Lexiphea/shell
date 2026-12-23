import QtQuick

// One page of a StackPage. The first has no name; the rest are opened with NexusState.openSubPage(name).
QtObject {
    property string name
    required property url page // The page's file
}
