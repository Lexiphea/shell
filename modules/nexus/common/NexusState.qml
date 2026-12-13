import QtQuick
import Quickshell

QtObject {
    property ShellScreen screen
    property bool isWindow
    property bool animatingContainer
    property int currentPageIdx
    property list<var> subPages // Open sub-pages of the current page, outermost first: { name, props }

    signal subPageOpened(subPage: var)
    signal subPageClosed

    // Sub-pages are named in PageCompRegistry; props are set on the page when it is created
    function openSubPage(name: string, props: var): void {
        const subPage = {
            name,
            props: props ?? {}
        };
        subPages.push(subPage);
        subPageOpened(subPage);
    }

    function closeSubPage(): void {
        subPageClosed();
        subPages.pop();
    }

    // Opens a page and then the named sub-pages, e.g. from a search result
    function navigate(page: int, names: var): void {
        if (page !== currentPageIdx) {
            // The new page opens subPages once it loads. Changing the page clears them, so they are set after it
            currentPageIdx = page;
            subPages = names.map(name => ({
                        name,
                        props: {}
                    }));
            return;
        }

        if (subPages.length === names.length && subPages.every((p, i) => p.name === names[i]))
            return;

        while (subPages.length > 0)
            closeSubPage();
        for (const name of names)
            openSubPage(name);
    }

    onCurrentPageIdxChanged: subPages.length = 0
}
