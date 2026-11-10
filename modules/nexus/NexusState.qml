import QtQuick
import Quickshell
import Quickshell.Bluetooth

QtObject {
    property ShellScreen screen
    property bool isWindow
    property bool animatingContainer
    property int currentPageIdx
    property list<int> subPageIdxStack

    property string selectedWallpaperCategory
    property BluetoothDevice selectedBtDevice
    property DesktopEntry selectedApp
    property int editingVpnIndex: -1
    property string selectedNetworkSsid
    property string selectedEthernetInterface
    property bool networkDetailsFromSaved
    property int editingItemIndex: -1 // Config list item opened in an edit sub-page

    signal subPageOpened(idx: int)
    signal subPageClosed

    function openSubPage(idx: int): void {
        subPageIdxStack.push(idx);
        subPageOpened(idx);
    }

    // Opens an edit sub-page for one item of a config list
    function openItem(subPage: int, index: int): void {
        editingItemIndex = index;
        openSubPage(subPage);
    }

    function closeSubPage(): void {
        subPageClosed();
        subPageIdxStack.pop();
    }

    // Opens a page and then the given stack of sub-pages, e.g. from a search result
    function navigate(page: int, subPages: list<int>): void {
        if (page !== currentPageIdx) {
            // The new page opens subPageIdxStack once it loads
            currentPageIdx = page;
            subPageIdxStack = subPages;
            return;
        }

        if (subPageIdxStack.length === subPages.length && subPageIdxStack.every((p, i) => p === subPages[i]))
            return;

        while (subPageIdxStack.length > 0)
            closeSubPage();
        for (const p of subPages)
            openSubPage(p);
    }

    onCurrentPageIdxChanged: subPageIdxStack.length = 0
}
