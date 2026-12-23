import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.modules.nexus.common

PageBase {
    id: root

    function status(enabled: bool): string {
        return enabled ? Tr.trCtx("Enabled", "panel status") : Tr.trCtx("Disabled", "panel status");
    }

    title: Tr.tr("Panels")

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        NavRow {
            first: true
            icon: "dashboard"
            text: Tr.tr("Dashboard")
            subtext: root.status(Config.dashboard.enabled)
            onClicked: root.nState.openSubPage("dashboard")
        }

        NavRow {
            icon: "dock_to_bottom"
            text: Tr.tr("Taskbar")
            subtext: Config.bar.persistent ? Tr.tr("Always visible") : Config.bar.showOnHover ? Tr.tr("Reveal on hover") : Tr.tr("Reveal on drag")
            onClicked: root.nState.openSubPage("taskbar")
        }

        NavRow {
            icon: "apps"
            text: Tr.tr("Launcher")
            subtext: root.status(Config.launcher.enabled)
            onClicked: root.nState.openSubPage("launcher")
        }

        NavRow {
            icon: "dock_to_right"
            text: Tr.tr("Sidebar")
            subtext: root.status(Config.sidebar.enabled)
            onClicked: root.nState.openSubPage("sidebar")
        }

        NavRow {
            icon: "construction"
            text: Tr.tr("Utilities")
            subtext: root.status(Config.utilities.enabled)
            onClicked: root.nState.openSubPage("utilities")
        }

        NavRow {
            icon: "power_settings_new"
            text: Tr.tr("Session menu")
            subtext: root.status(Config.session.enabled)
            onClicked: root.nState.openSubPage("session")
        }

        NavRow {
            icon: "tune"
            text: Tr.tr("On-screen display")
            subtext: root.status(Config.osd.enabled)
            onClicked: root.nState.openSubPage("osd")
        }

        NavRow {
            last: true
            icon: "lock"
            text: Tr.tr("Lock screen")
            subtext: Tr.tr("Logo, fingerprint, face unlock")
            onClicked: root.nState.openSubPage("lock")
        }
    }
}
