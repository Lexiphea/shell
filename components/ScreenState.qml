import Quickshell

PersistentProperties {
    required property ShellScreen modelData

    // Set by ShellState while the monitor has focus, and for a minute after. Panels stay loaded meanwhile, so they open
    // straight away and moving between monitors doesn't rebuild them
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
