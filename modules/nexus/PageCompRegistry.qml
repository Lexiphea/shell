pragma Singleton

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

    // Same order as PageRegistry.pages
    readonly property list<Component> pageComps: [
        // Appearance
        Component {
            // Wallpaper & style
            StackPage {
                SubPage {
                    WallpaperAndStyle {}
                }
                SubPage {
                    name: "wallpapers"

                    WallpaperSelect {}
                }
                SubPage {
                    name: "wallpaperCategory"

                    WallpaperCategory {}
                }
                SubPage {
                    name: "desktopClock"

                    DesktopClockPage {}
                }
                SubPage {
                    name: "visualiser"

                    VisualiserPage {}
                }
            }
        },

        // Connectivity
        Component {
            // Network
            StackPage {
                SubPage {
                    NetworkPage {}
                }
                SubPage {
                    name: "ethernet"

                    EthernetDetailPage {}
                }
                SubPage {
                    name: "addNetwork"

                    AddNetworkPage {}
                }
                SubPage {
                    name: "network"

                    NetworkDetailPage {}
                }
                SubPage {
                    name: "vpn"

                    AddVpnPage {}
                }
                SubPage {
                    name: "allNetworks"

                    AllNetworksPage {}
                }
                SubPage {
                    name: "savedNetworks"

                    SavedNetworksPage {}
                }
            }
        },
        Component {
            // Bluetooth
            StackPage {
                SubPage {
                    BluetoothPage {}
                }
                SubPage {
                    name: "device"

                    BtDeviceInfo {}
                }
                SubPage {
                    name: "pairing"

                    BluetoothPairing {}
                }
            }
        },
        Component {
            // Audio
            StackPage {
                SubPage {
                    AudioPage {}
                }
                SubPage {
                    name: "appVolumes"

                    AppVolumes {}
                }
            }
        },

        // Shell
        Component {
            // Panels
            StackPage {
                SubPage {
                    PanelsPage {}
                }
                SubPage {
                    name: "dashboard"

                    DashboardPanel {}
                }
                SubPage {
                    name: "taskbar"

                    TaskbarPanel {}
                }
                SubPage {
                    name: "launcher"

                    LauncherPanel {}
                }
                SubPage {
                    name: "sidebar"

                    SidebarPanel {}
                }
                SubPage {
                    name: "utilities"

                    UtilitiesPanel {}
                }

                // Taskbar component sub-pages
                SubPage {
                    name: "workspaces"

                    BarWorkspaces {}
                }
                SubPage {
                    name: "activeWindow"

                    BarActiveWindow {}
                }
                SubPage {
                    name: "tray"

                    BarTray {}
                }
                SubPage {
                    name: "statusIcons"

                    BarStatusIcons {}
                }
                SubPage {
                    name: "clock"

                    BarClock {}
                }

                SubPage {
                    name: "session"

                    SessionPanel {}
                }
                SubPage {
                    name: "osd"

                    OsdPanel {}
                }
                SubPage {
                    name: "lock"

                    LockPanel {}
                }

                // Workspaces sub-page
                SubPage {
                    name: "iconRules"

                    BarIconRules {}
                }

                // Launcher sub-page
                SubPage {
                    name: "launcherAction"

                    LauncherActionPage {}
                }
            }
        },
        Component {
            // Apps
            StackPage {
                SubPage {
                    AppsPage {}
                }
                SubPage {
                    name: "allApps"

                    AllApps {}
                }
                SubPage {
                    name: "app"

                    AppInfo {}
                }
            }
        },
        Component {
            // Services
            StackPage {
                SubPage {
                    ServicesPage {}
                }
                SubPage {
                    name: "notifications"

                    NotificationsPage {}
                }
            }
        },
        Component {
            // Power
            StackPage {
                SubPage {
                    PowerPage {}
                }
                SubPage {
                    name: "idleTimeout"

                    IdleTimeoutPage {}
                }
                SubPage {
                    name: "batteryWarning"

                    BatteryWarningPage {}
                }
            }
        },
        Component {
            // Language & region
            StackPage {
                SubPage {
                    LanguageAndRegion {}
                }
            }
        },

        // About
        Component {
            StackPage {
                SubPage {
                    AboutPage {}
                }
            }
        }
    ]
}
