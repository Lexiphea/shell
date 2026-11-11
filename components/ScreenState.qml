import Quickshell

PersistentProperties {
    required property ShellScreen modelData

    // Set by ShellState once the monitor has had focus. Panels preload then and stay loaded, so moving between monitors doesn't rebuild them
    property bool preload

    // Drawer visibilities
    property bool bar
    property bool osd
    property bool session
    property bool launcher
    property bool dashboard
    property bool utilities
    property bool sidebar

    // Dashboard state
    property int dashboardTab
    property date dashboardDate: new Date()
}
