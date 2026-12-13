import QtQuick

// StyledText's fade when its text changes. Its own file so StyledText only creates it once it animates
SequentialAnimation {
    id: root

    required property Item label

    Anim {
        target: root.label
        property: "opacity"
        to: 0
        type: Anim.FastEffects
    }
    PropertyAction {}
    Anim {
        target: root.label
        property: "opacity"
        to: 1
        type: Anim.DefaultEffects
    }
}
