import QtQuick

// One page of a StackPage. The first has no name; the rest are opened with NexusState.openSubPage(name).
QtObject {
    property string name
    default required property Component page
}
