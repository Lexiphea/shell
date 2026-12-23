pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Quickshell
import Caelestia
import Caelestia.Components
import Caelestia.Config
import Caelestia.I18n
import Caelestia.Models
import qs.components
import qs.components.controls
import qs.components.filedialog
import qs.services
import qs.utils
import qs.modules.nexus.common

PageBase {
    id: root

    title: Tr.tr("Wallpapers")
    isSubPage: true

    Component.onCompleted: Wallpapers.ensureLoaded()

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.small

        ButtonRow {
            Layout.bottomMargin: Tokens.spacing.medium
            Layout.alignment: Qt.AlignHCenter
            spacing: Tokens.spacing.small

            IconTextButton {
                icon: "photo_library"
                text: Tr.tr("Browse")
                font: Tokens.font.body.large
                isRound: true
                shapeMorph: true
                horizontalPadding: Tokens.padding.extraLarge
                verticalPadding: Tokens.padding.medium
                onClicked: browseDialog.open()

                FileDialog {
                    id: browseDialog

                    title: Tr.tr("Select a wallpaper")
                    filterLabel: Tr.tr("Image and video files")
                    filters: Images.validWallpaperExtensions
                    onAccepted: path => {
                        Wallpapers.setWallpaper(path);
                        root.nState.closeSubPage();
                    }
                }
            }

            IconTextButton {
                icon: "shuffle"
                text: Tr.tr("Random")
                font: Tokens.font.body.large
                isRound: true
                shapeMorph: true
                horizontalPadding: Tokens.padding.extraLarge
                verticalPadding: Tokens.padding.medium
                type: IconTextButton.Tonal
                onClicked: {
                    Wallpapers.setRandom();
                    root.nState.closeSubPage();
                }
            }
        }

        StyledText {
            text: Tr.tr("Local wallpapers")
            font: Tokens.font.title.small
        }

        // Rows are built as they scroll into view: one tile per wallpaper up front stalls the page on large libraries
        LazyListView {
            id: localWalls

            readonly property int perRow: Config.nexus.wallpapersPerRow
            readonly property real columnSpacing: Tokens.spacing.large
            readonly property real tileWidth: (width - columnSpacing * (perRow - 1)) / perRow

            Layout.fillWidth: true
            visible: count > 0
            implicitHeight: contentHeight
            spacing: Tokens.spacing.medium
            // A square tile plus roughly its label
            estimatedHeight: tileWidth + Tokens.font.label.small.pointSize * 3
            asynchronous: true
            cacheBuffer: root.flickable.height

            useCustomViewport: true
            viewport: {
                CUtils.dependency(tWatcher.transform);
                return Qt.rect(0, root.flickable.contentY - mapToItem(root.flickable.contentItem, 0, 0).y, width, root.flickable.height);
            }

            model: ScriptModel {
                values: {
                    const walls = Wallpapers.list;
                    const baseDir = Paths.wallsdir;
                    const categories = {};
                    const list = [];
                    for (const w of walls) {
                        if (w.parentDir !== baseDir) {
                            const category = Wallpapers.getCategoryFor(w);
                            if (category && (!(category in categories) || categories[category].name.localeCompare(w.name) > 0))
                                categories[category] = w;
                        } else {
                            list.push(w);
                        }
                    }
                    list.push(...Object.values(categories));
                    list.sort((a, b) => ((a.parentDir === baseDir) - (b.parentDir === baseDir)) || a.name.localeCompare(b.name));

                    const rows = [];
                    for (let i = 0; i < list.length; i += localWalls.perRow)
                        rows.push(list.slice(i, i + localWalls.perRow));
                    return rows;
                }
            }

            delegate: Component {
                RowLayout {
                    id: row

                    required property var modelData

                    // A new row has no tile heights until its layout runs, and the page would jump by that much
                    LazyListView.preferredHeight: implicitHeight > localWalls.tileWidth ? implicitHeight : localWalls.estimatedHeight
                    spacing: localWalls.columnSpacing

                    Repeater {
                        model: localWalls.perRow

                        WallItem {
                            required property int index
                            readonly property FileSystemEntry entry: row.modelData[index] ?? null

                            // Empty placeholders for sizing
                            opacity: entry ? 1 : 0
                            enabled: entry

                            source: String(entry?.path ?? "")
                            text: {
                                if (!entry)
                                    return "";

                                if (entry.parentDir !== Paths.wallsdir) {
                                    const category = Wallpapers.getCategoryFor(entry);
                                    return category.slice(0, 1).toUpperCase() + category.slice(1);
                                }
                                return entry.name;
                            }
                            onClicked: {
                                if (entry.parentDir !== Paths.wallsdir) {
                                    root.nState.openSubPage("wallpaperCategory", {
                                        category: Wallpapers.getCategoryFor(entry)
                                    });
                                } else {
                                    Wallpapers.setWallpaper(entry.path);
                                    root.nState.closeSubPage();
                                }
                            }
                        }
                    }
                }
            }

            TransformWatcher {
                id: tWatcher

                a: root.flickable.contentItem
                b: localWalls
            }
        }

        Loader {
            Layout.fillWidth: true

            asynchronous: true
            active: localWalls.count === 0
            visible: active

            sourceComponent: StyledRect {
                color: Colours.tPalette.m3surfaceContainer
                radius: Tokens.rounding.extraLarge
                implicitHeight: noWallsLayout.implicitHeight + Tokens.padding.extraExtraLarge * 2

                ColumnLayout {
                    id: noWallsLayout

                    anchors.centerIn: parent
                    spacing: Tokens.spacing.extraSmall

                    MaterialIcon {
                        Layout.alignment: Qt.AlignHCenter
                        text: "hide_image"
                        color: Colours.palette.m3outline
                        fontStyle: Tokens.font.icon.extraLarge
                    }

                    StyledText {
                        Layout.alignment: Qt.AlignHCenter
                        text: Tr.tr("No local wallpapers found")
                        color: Colours.palette.m3outline
                        font: Tokens.font.title.small
                    }
                }
            }
        }
    }
}
