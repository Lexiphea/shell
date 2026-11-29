pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Caelestia.Config
import qs.components.controls
import qs.services
import qs.utils
import qs.modules.launcher.items

PathView {
    id: root

    required property SearchBar search
    required property var screenState
    required property var panels
    required property var content

    readonly property int itemWidth: Tokens.sizes.launcher.wallpaperWidth * 0.8 + Tokens.padding.medium * 2

    readonly property int numItems: {
        const screen = (QsWindow.window as QsWindow)?.screen;
        if (!screen)
            return 0;

        // Screen width - 4x outer rounding - 2x max side thickness (cause centered)
        const barMargins = Math.max(Config.border.thickness, panels.bar.implicitWidth);
        let outerMargins = 0;
        if (panels.popouts.hasCurrent && panels.popouts.currentCenter + panels.popouts.nonAnimHeight / 2 > screen.height - content.implicitHeight - Config.border.thickness * 2)
            outerMargins = panels.popouts.nonAnimWidth;
        if ((screenState.utilities || screenState.sidebar) && panels.utilities.implicitWidth > outerMargins)
            outerMargins = panels.utilities.implicitWidth;
        const maxWidth = screen.width - Config.border.rounding * 4 - (barMargins + outerMargins) * 2;

        if (maxWidth <= 0)
            return 0;

        const maxItemsOnScreen = Math.floor(maxWidth / itemWidth);
        const visible = Math.min(maxItemsOnScreen, Config.launcher.maxWallpapers, scriptModel.values.length);

        if (visible === 2)
            return 1;
        if (visible > 1 && visible % 2 === 0)
            return visible - 1;
        return visible;
    }

    property bool _videoPreloaded: false

    function preview(): void {
        const path = (currentItem as WallpaperItem)?.modelData.path;
        if (path && !(Wallpapers.showPreview && Wallpapers.previewPath === path))
            Wallpapers.preview(path);
    }

    function preloadVideoIfNeeded(): void {
        // Previewing a video wallpaper loads the media backend, which would otherwise freeze the UI on the first one
        if (!_videoPreloaded && Wallpapers.list.some(w => Images.isVideo(w.path))) {
            _videoPreloaded = true;
            Wallpapers.video.preload();
        }
    }

    model: ScriptModel {
        id: scriptModel

        readonly property string search: root.search.text.split(" ").slice(1).join(" ")

        values: Wallpapers.query(search)
        onValuesChanged: {
            // Only preview once typing pauses, not each search's first match straight away
            previewTimer.restart();
            root.currentIndex = search ? 0 : values.findIndex(w => w.path === Wallpapers.actualCurrent);
            root.preloadVideoIfNeeded();
        }
    }

    Component.onCompleted: {
        Wallpapers.ensureLoaded();
        currentIndex = Wallpapers.list.findIndex(w => w.path === Wallpapers.actualCurrent);
        preloadVideoIfNeeded();
    }
    Component.onDestruction: Wallpapers.stopPreview()

    // Preview straight away, but while the selection keeps moving only where it stops, as each preview loads the
    // wallpaper and its colours
    onCurrentItemChanged: {
        if (!previewTimer.running)
            preview();
        previewTimer.restart();
    }

    implicitWidth: Math.min(numItems, count) * itemWidth
    pathItemCount: numItems
    cacheItemCount: 4

    snapMode: PathView.SnapToItem
    preferredHighlightBegin: 0.5
    preferredHighlightEnd: 0.5
    highlightRangeMode: PathView.StrictlyEnforceRange

    delegate: WallpaperItem {
        screenState: root.screenState
    }

    path: Path {
        startY: root.height / 2

        PathAttribute {
            name: "z"
            value: 0
        }
        PathLine {
            x: root.width / 2
            relativeY: 0
        }
        PathAttribute {
            name: "z"
            value: 1
        }
        PathLine {
            x: root.width
            relativeY: 0
        }
    }

    Timer {
        id: previewTimer

        interval: 150
        onTriggered: root.preview()
    }

    CustomMouseArea {
        function onWheel(event: WheelEvent): void {
            if (event.angleDelta.y > 0)
                root.decrementCurrentIndex();
            else if (event.angleDelta.y < 0)
                root.incrementCurrentIndex();
        }

        anchors.fill: parent
    }
}
