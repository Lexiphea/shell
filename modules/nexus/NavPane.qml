import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.components
import qs.components.controls
import qs.services
import qs.modules.nexus
import qs.modules.nexus.common
import qs.modules.nexus.navpane

ColumnLayout {
    id: root

    required property NexusState nState

    function openResult(entry: var): void {
        root.nState.navigate(entry.page, entry.subPages);
        searchBar.clear();
        searchBar.focus = false;
    }

    spacing: Tokens.spacing.large

    SearchBar {
        id: searchBar

        readonly property bool searching: text.trim() !== ""
        readonly property list<var> results: SearchIndex.search(text)

        Layout.fillWidth: true

        placeholderText: Tr.tr("Search settings")
        font: Tokens.font.body.large

        bg.color: Colours.tPalette.m3surfaceContainerLowest
        bg.border.color: Colours.palette.m3outlineVariant
        searchIcon.fontStyle: Tokens.font.icon.medium
        searchIcon.anchors.leftMargin: Tokens.padding.largeIncreased
        clearIcon.font: Tokens.font.icon.medium
        clearIcon.padding: Tokens.padding.extraSmall

        Keys.onEscapePressed: clear()
        onAccepted: {
            if (results.length > 0)
                root.openResult(results[0]);
        }

        Behavior on bg.border.color {
            CAnim {}
        }
    }

    SearchResults {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.topMargin: -topMargin
        Layout.bottomMargin: -bottomMargin
        visible: searchBar.searching
        results: searchBar.results
        onActivated: entry => root.openResult(entry)
    }

    NavLocations {
        Layout.fillWidth: true
        visible: !searchBar.searching
        Layout.fillHeight: true
        Layout.topMargin: -topMargin
        Layout.bottomMargin: -bottomMargin
        nState: root.nState
        pages: PageRegistry.pages
    }
}
