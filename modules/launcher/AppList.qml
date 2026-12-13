pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Widgets
import Caelestia
import Caelestia.Config
import qs.components
import qs.components.containers
import qs.components.controls
import qs.services
import qs.modules.launcher.items
import qs.modules.launcher.services

StyledListView {
    id: root

    required property SearchBar search
    required property ScreenState screenState

    property string displayText

    // Raycast style inline calculator. Like vicinae, it only shows when nothing else matches so it never takes
    // Enter from an app, unless the query starts with "=" to force it
    readonly property var calc: results.calc
    readonly property var results: {
        const values = Apps.search(displayText, Actions.list);
        const query = displayText.trim();
        const forced = query.startsWith("=");
        if (!forced && (values.length > 0 || query.length < 3))
            return {
                values
            };

        const expr = forced ? query.slice(1) : query;
        CUtils.dependency(Soulver.revision); // The answer arrives asynchronously, so re-run once it does
        const result = Soulver.eval(expr);
        if (!result || result.value === expr.trim())
            return {
                values
            };
        values.unshift(calcEntry);
        return {
            values,
            calc: Object.assign({
                question: expr.trim()
            }, result)
        };
    }

    function syncDisplayText(): void {
        // Also while hidden, so it reopens on fresh results instead of animating away the last search
        if (screenState.launcher || !visible)
            displayText = search.text;
    }

    reuseItems: true
    model: ScriptModel {
        values: root.results.values
        onValuesChanged: root.currentIndex = 0
    }

    spacing: Tokens.spacing.small
    orientation: Qt.Vertical
    // The calculator card is double height
    implicitHeight: (Tokens.sizes.launcher.itemHeight + spacing) * Math.min(Config.launcher.maxShown, count) - spacing + (calc ? Tokens.sizes.launcher.itemHeight : 0)

    preferredHighlightBegin: 0
    preferredHighlightEnd: height
    highlightRangeMode: ListView.ApplyRange

    highlightFollowsCurrentItem: false
    highlight: StyledRect {
        radius: Tokens.rounding.large
        color: Colours.palette.m3onSurface
        opacity: 0.08

        y: root.currentItem?.y ?? 0
        implicitWidth: root.width
        implicitHeight: root.currentItem?.implicitHeight ?? 0

        Behavior on y {
            Anim {}
        }
    }

    Component.onCompleted: displayText = search.text
    onVisibleChanged: syncDisplayText()

    delegate: appItem

    StyledScrollBar.vertical: StyledScrollBar {
        flickable: root
    }

    move: Transition {
        Anim {
            property: "y"
            type: Anim.FastSpatial
        }
    }

    addDisplaced: Transition {
        Anim {
            property: "y"
            type: Anim.StandardSmall
        }
    }

    displaced: Transition {
        Anim {
            property: "y"
            type: Anim.FastSpatial
        }
    }

    QtObject {
        id: calcEntry
    }

    // Loads every app icon at the row size up front once per unique icon size, so a new result doesn't stall typing
    Loader {
        readonly property int preloadSize: Math.round((Tokens.sizes.launcher.itemHeight - Tokens.padding.small * 2) * 0.8)

        active: Apps.isIconPreloadOwner(preloadSize, root)
        Component.onDestruction: Apps.releaseIconPreloadOwner(preloadSize, root)

        sourceComponent: Repeater {
            model: DesktopEntries.applications

            IconImage {
                required property DesktopEntry modelData

                visible: false
                asynchronous: true
                implicitSize: (Tokens.sizes.launcher.itemHeight - Tokens.padding.small * 2) * 0.8
                source: Quickshell.iconPath(modelData.icon, "image-missing")
            }
        }
    }

    Component {
        id: appItem

        Loader {
            id: entry

            required property var modelData

            function activate(): void {
                // AppItem, ActionItem and SoulverItem all have activate()
                item.activate(); // qmllint disable missing-property
            }

            anchors.left: parent?.left
            anchors.right: parent?.right

            sourceComponent: modelData === calcEntry ? soulverItem : (modelData as DesktopEntry) ? desktopEntry : actionEntry

            Component {
                id: desktopEntry

                AppItem {
                    modelData: entry.modelData as DesktopEntry
                    screenState: root.screenState
                }
            }

            Component {
                id: actionEntry

                ActionItem {
                    modelData: entry.modelData
                    list: root
                }
            }
        }
    }

    Component {
        id: soulverItem

        SoulverItem {
            list: root
        }
    }

    Connections {
        function onTextChanged() {
            root.syncDisplayText();
        }

        target: root.search
    }
}
