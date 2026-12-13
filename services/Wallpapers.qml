pragma Singleton

import QtQuick
import Quickshell
import Quickshell.Io
import Caelestia.Config
import Caelestia.Models
import qs.services
import qs.utils

Singleton {
    id: root

    readonly property list<FileSystemEntry> list: wallpapers.entries

    readonly property string currentNamePath: `${Paths.state}/wallpaper/path.txt`
    readonly property list<string> smartArg: GlobalConfig.services.smartScheme ? [] : ["--no-smart"]
    readonly property string fallback: Quickshell.shellPath("assets/wallpaper.webp")

    property bool showPreview: false
    readonly property string current: showPreview ? previewPath : actualCurrent
    property string previewPath
    property string actualCurrent
    property bool previewColourLock
    property bool pendingPreviewClear
    property bool _scanRequested: false
    // Decodes a video wallpaper once for every screen showing it. Null until a video is used, as it loads Qt
    // Multimedia and FFmpeg; then it stays, releasing its player while no video shows
    readonly property var video: videoLoader.item
    property bool videoUsed

    // Loads the media backend ahead of the first video, so previewing one doesn't stall the UI
    function preloadVideo(): void {
        if (video)
            video.preload();
        else
            videoUsed = true; // Preloads once loaded
    }

    function ensureLoaded(): void {
        _scanRequested = true;
    }

    function getCategoryFor(w: FileSystemEntry): string {
        let category = w.parentDir.slice(Paths.wallsdir.length + 1);
        if (category.includes("/"))
            category = category.slice(0, category.indexOf("/"));
        return category;
    }

    function query(search: string): var {
        ensureLoaded();
        return Fuzzy.search(list, search, "relativePath");
    }

    function setRandom(): void {
        Quickshell.execDetached(["caelestia", "wallpaper", "-r", ...smartArg]);
    }

    function setWallpaper(path: string): void {
        actualCurrent = path;
        Quickshell.execDetached(["caelestia", "wallpaper", "-f", path, ...smartArg]);
    }

    function preview(path: string): void {
        previewPath = path;
        showPreview = true;
        pendingPreviewClear = false;

        if (Colours.scheme === "dynamic")
            getPreviewColoursProc.exec(["caelestia", "wallpaper", "-p", path, ...smartArg]);
    }

    function stopPreview(): void {
        showPreview = false;
        if (previewColourLock)
            pendingPreviewClear = true;
        else
            Colours.showPreview = false;
    }

    onCurrentChanged: {
        if (Images.isVideo(current))
            videoUsed = true;
    }
    onPreviewColourLockChanged: {
        if (!previewColourLock && pendingPreviewClear) {
            pendingPreviewClear = false;
            Colours.showPreview = false;
        }
    }

    IpcHandler {
        function get(): string {
            return root.actualCurrent;
        }

        function set(path: string): void {
            root.setWallpaper(path);
        }

        function list(): string {
            if (!root._scanRequested) {
                root._scanRequested = true;
                wallpapers.loadSync();
            }
            return root.list.map(w => w.path).join("\n");
        }

        target: "wallpaper"
    }

    FileView {
        path: root.currentNamePath
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: {
            const wall = text().trim();
            if (wall)
                root.actualCurrent = wall;
            else
                root.setWallpaper(root.fallback);
        }
        onLoadFailed: root.setWallpaper(root.fallback)
    }

    LazyLoader {
        id: videoLoader

        // Set only once needed, as LazyLoader compiles its source (and loads its imports) straight away. It only
        // creates the item if it becomes active after the source is set
        source: root.videoUsed ? Qt.resolvedUrl("WallpaperVideo.qml") : ""
        active: source !== ""
        onItemChanged: item?.preload() // qmllint disable missing-property
    }

    FileSystemModel {
        id: wallpapers

        recursive: true
        path: root._scanRequested ? Paths.wallsdir : ""
        filter: FileSystemModel.Images | FileSystemModel.Videos
    }

    Process {
        id: getPreviewColoursProc

        stdout: StdioCollector {
            onStreamFinished: {
                Colours.load(text, true);
                Colours.showPreview = true;
            }
        }
    }
}
