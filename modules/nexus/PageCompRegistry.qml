pragma Singleton

// The page imports are unused here, but Quickshell only registers the qs modules it finds imported, and the pages
// need them. Importing a module doesn't compile its files
// qmllint disable unused-imports
import QtQuick
import qs.modules.nexus.common
import qs.modules.nexus.pages
import qs.modules.nexus.pages.apps
import qs.modules.nexus.pages.audio
import qs.modules.nexus.pages.bluetooth
import qs.modules.nexus.pages.network
import qs.modules.nexus.pages.panels
import qs.modules.nexus.pages.power
import qs.modules.nexus.pages.services
import qs.modules.nexus.pages.wallandstyle
import qs.modules.nexus.pages.panels.taskbar

QtObject {
    id: root

    // Same order as PageRegistry.pages. Pages are given by URL so each is only compiled once opened, and can be
    // dropped again once Nexus closes, rather than all of them being compiled and kept alive with this singleton
    readonly property list<Component> pageComps: [
        // Appearance
        Component {
            // Wallpaper & style
            StackPage {
                SubPage {
                    page: Qt.resolvedUrl("pages/WallpaperAndStyle.qml")
                }
                SubPage {
                    name: "wallpapers"
                    page: Qt.resolvedUrl("pages/wallandstyle/WallpaperSelect.qml")
                }
                SubPage {
                    name: "wallpaperCategory"
                    page: Qt.resolvedUrl("pages/wallandstyle/WallpaperCategory.qml")
                }
                SubPage {
                    name: "desktopClock"
                    page: Qt.resolvedUrl("pages/wallandstyle/DesktopClockPage.qml")
                }
                SubPage {
                    name: "visualiser"
                    page: Qt.resolvedUrl("pages/wallandstyle/VisualiserPage.qml")
                }
            }
        },

        // Connectivity
        Component {
            // Network
            StackPage {
                SubPage {
                    page: Qt.resolvedUrl("pages/NetworkPage.qml")
                }
                SubPage {
                    name: "ethernet"
                    page: Qt.resolvedUrl("pages/network/EthernetDetailPage.qml")
                }
                SubPage {
                    name: "addNetwork"
                    page: Qt.resolvedUrl("pages/network/AddNetworkPage.qml")
                }
                SubPage {
                    name: "network"
                    page: Qt.resolvedUrl("pages/network/NetworkDetailPage.qml")
                }
                SubPage {
                    name: "vpn"
                    page: Qt.resolvedUrl("pages/network/AddVpnPage.qml")
                }
                SubPage {
                    name: "allNetworks"
                    page: Qt.resolvedUrl("pages/network/AllNetworksPage.qml")
                }
                SubPage {
                    name: "savedNetworks"
                    page: Qt.resolvedUrl("pages/network/SavedNetworksPage.qml")
                }
            }
        },
        Component {
            // Bluetooth
            StackPage {
                SubPage {
                    page: Qt.resolvedUrl("pages/BluetoothPage.qml")
                }
                SubPage {
                    name: "device"
                    page: Qt.resolvedUrl("pages/bluetooth/BtDeviceInfo.qml")
                }
                SubPage {
                    name: "pairing"
                    page: Qt.resolvedUrl("pages/bluetooth/BluetoothPairing.qml")
                }
            }
        },
        Component {
            // Audio
            StackPage {
                SubPage {
                    page: Qt.resolvedUrl("pages/AudioPage.qml")
                }
                SubPage {
                    name: "appVolumes"
                    page: Qt.resolvedUrl("pages/audio/AppVolumes.qml")
                }
            }
        },

        // Shell
        Component {
            // Panels
            StackPage {
                SubPage {
                    page: Qt.resolvedUrl("pages/PanelsPage.qml")
                }
                SubPage {
                    name: "dashboard"
                    page: Qt.resolvedUrl("pages/panels/DashboardPanel.qml")
                }
                SubPage {
                    name: "taskbar"
                    page: Qt.resolvedUrl("pages/panels/TaskbarPanel.qml")
                }
                SubPage {
                    name: "launcher"
                    page: Qt.resolvedUrl("pages/panels/LauncherPanel.qml")
                }
                SubPage {
                    name: "sidebar"
                    page: Qt.resolvedUrl("pages/panels/SidebarPanel.qml")
                }
                SubPage {
                    name: "utilities"
                    page: Qt.resolvedUrl("pages/panels/UtilitiesPanel.qml")
                }

                // Taskbar component sub-pages
                SubPage {
                    name: "workspaces"
                    page: Qt.resolvedUrl("pages/panels/taskbar/BarWorkspaces.qml")
                }
                SubPage {
                    name: "activeWindow"
                    page: Qt.resolvedUrl("pages/panels/taskbar/BarActiveWindow.qml")
                }
                SubPage {
                    name: "tray"
                    page: Qt.resolvedUrl("pages/panels/taskbar/BarTray.qml")
                }
                SubPage {
                    name: "statusIcons"
                    page: Qt.resolvedUrl("pages/panels/taskbar/BarStatusIcons.qml")
                }
                SubPage {
                    name: "clock"
                    page: Qt.resolvedUrl("pages/panels/taskbar/BarClock.qml")
                }

                SubPage {
                    name: "session"
                    page: Qt.resolvedUrl("pages/panels/SessionPanel.qml")
                }
                SubPage {
                    name: "osd"
                    page: Qt.resolvedUrl("pages/panels/OsdPanel.qml")
                }
                SubPage {
                    name: "lock"
                    page: Qt.resolvedUrl("pages/panels/LockPanel.qml")
                }

                // Workspaces sub-page
                SubPage {
                    name: "iconRules"
                    page: Qt.resolvedUrl("pages/panels/taskbar/BarIconRules.qml")
                }

                // Launcher sub-page
                SubPage {
                    name: "launcherAction"
                    page: Qt.resolvedUrl("pages/panels/LauncherActionPage.qml")
                }
            }
        },
        Component {
            // Apps
            StackPage {
                SubPage {
                    page: Qt.resolvedUrl("pages/AppsPage.qml")
                }
                SubPage {
                    name: "allApps"
                    page: Qt.resolvedUrl("pages/apps/AllApps.qml")
                }
                SubPage {
                    name: "app"
                    page: Qt.resolvedUrl("pages/apps/AppInfo.qml")
                }
            }
        },
        Component {
            // Services
            StackPage {
                SubPage {
                    page: Qt.resolvedUrl("pages/ServicesPage.qml")
                }
                SubPage {
                    name: "notifications"
                    page: Qt.resolvedUrl("pages/services/NotificationsPage.qml")
                }
            }
        },
        Component {
            // Power
            StackPage {
                SubPage {
                    page: Qt.resolvedUrl("pages/PowerPage.qml")
                }
                SubPage {
                    name: "idleTimeout"
                    page: Qt.resolvedUrl("pages/power/IdleTimeoutPage.qml")
                }
                SubPage {
                    name: "batteryWarning"
                    page: Qt.resolvedUrl("pages/power/BatteryWarningPage.qml")
                }
            }
        },
        Component {
            // Language & region
            StackPage {
                SubPage {
                    page: Qt.resolvedUrl("pages/LanguageAndRegion.qml")
                }
            }
        },

        // About
        Component {
            StackPage {
                SubPage {
                    page: Qt.resolvedUrl("pages/AboutPage.qml")
                }
            }
        }
    ]
}
