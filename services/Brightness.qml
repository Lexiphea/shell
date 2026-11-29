pragma Singleton
pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Io
import Caelestia.Config
import qs.components.misc
import qs.services

Singleton {
    id: root

    property var ddcBuses: ({}) // Connector name -> I2C bus number
    property var ddcProbed: ({}) // Connector names already covered by a ddcutil detect
    readonly property list<Monitor> monitors: variants.instances
    property bool appleDisplayPresent: false

    function getMonitorForScreen(screen: ShellScreen): var {
        return monitors.find(m => m.modelData === screen);
    }

    function getMonitor(query: string): var {
        if (query === "active") {
            return monitors.find(m => Hypr.monitorFor(m.modelData)?.focused);
        }

        if (query.startsWith("model:")) {
            const model = query.slice(6);
            return monitors.find(m => m.modelData.model === model);
        }

        if (query.startsWith("serial:")) {
            const serial = query.slice(7);
            return monitors.find(m => m.modelData.serialNumber === serial);
        }

        if (query.startsWith("id:")) {
            const id = parseInt(query.slice(3), 10);
            return monitors.find(m => Hypr.monitorFor(m.modelData)?.id === id);
        }

        return monitors.find(m => m.modelData.name === query);
    }

    function increaseBrightness(): void {
        getMonitor("active")?.step(1);
    }

    function decreaseBrightness(): void {
        getMonitor("active")?.step(-1);
    }

    // Probing takes ~0.5s of driver time, so only probe when a screen appears that hasn't been probed yet
    onMonitorsChanged: {
        if (Quickshell.screens.some(s => !root.ddcProbed[s.name]))
            ddcTimer.restart();
        if (!root.appleDisplayPresent && !asdbctlProc.running && Quickshell.screens.some(s => s.model.startsWith("StudioDisplay")))
            asdbctlProc.running = true;
    }

    Variants {
        id: variants

        model: Quickshell.screens // Don't respect excluded screens cause ipc

        Monitor {}
    }

    Process {
        id: asdbctlProc

        running: Quickshell.screens.some(s => s.model.startsWith("StudioDisplay"))
        command: ["sh", "-c", "asdbctl get"] // To avoid warnings if asdbctl is not installed
        stdout: StdioCollector {
            onStreamFinished: root.appleDisplayPresent = text.trim().length > 0
        }
    }

    // ddcutil's I2C probing holds the NVIDIA driver lock for ~0.5s, which stalls GL setup of new windows until it
    // finishes, so only probe once they have drawn
    Timer {
        id: ddcTimer

        interval: 1000
        onTriggered: {
            for (const s of Quickshell.screens)
                root.ddcProbed[s.name] = true;
            ddcProc.running = true;
        }
    }

    Process {
        id: ddcProc

        command: ["ddcutil", "detect", "--brief"]
        stdout: StdioCollector {
            onStreamFinished: {
                // Merge, as screens unplugged since their probe are left out but won't be probed again
                const buses = Object.assign({}, root.ddcBuses);
                for (const d of text.trim().split("\n\n").filter(d => d.startsWith("Display "))) {
                    const connector = d.match(/DRM connector:\s+(.*)/)[1].replace(/^card\d+-/, ""); // strip "card1-"
                    buses[connector] = d.match(/I2C bus:[ ]*\/dev\/i2c-([0-9]+)/)[1];
                }
                root.ddcBuses = buses;
            }
        }
    }

    // qmllint disable unresolved-type
    CustomShortcut {
        // qmllint enable unresolved-type
        name: "brightnessUp"
        description: "Increase brightness"
        onPressed: root.increaseBrightness()
    }

    // qmllint disable unresolved-type
    CustomShortcut {
        // qmllint enable unresolved-type
        name: "brightnessDown"
        description: "Decrease brightness"
        onPressed: root.decreaseBrightness()
    }

    IpcHandler {
        function get(): real {
            return getFor("active");
        }

        // Allows searching by active/model/serial/id/name
        function getFor(query: string): real {
            return root.getMonitor(query)?.brightness ?? -1;
        }

        function set(value: string): string {
            return setFor("active", value);
        }

        // Handles brightness value like brightnessctl: 0.1, +0.1, 0.1-, 10%, +10%, 10%-
        function setFor(query: string, value: string): string {
            const monitor = root.getMonitor(query);
            if (!monitor)
                return "Invalid monitor: " + query;

            let targetBrightness;
            if (value.endsWith("%-")) {
                const percent = parseFloat(value.slice(0, -2));
                targetBrightness = monitor.brightness - (percent / 100);
            } else if (value.startsWith("+") && value.endsWith("%")) {
                const percent = parseFloat(value.slice(1, -1));
                targetBrightness = monitor.brightness + (percent / 100);
            } else if (value.endsWith("%")) {
                const percent = parseFloat(value.slice(0, -1));
                targetBrightness = percent / 100;
            } else if (value.startsWith("+")) {
                const increment = parseFloat(value.slice(1));
                targetBrightness = monitor.brightness + increment;
            } else if (value.endsWith("-")) {
                const decrement = parseFloat(value.slice(0, -1));
                targetBrightness = monitor.brightness - decrement;
            } else if (value.includes("%") || value.includes("-") || value.includes("+")) {
                return `Invalid brightness format: ${value}\nExpected: 0.1, +0.1, 0.1-, 10%, +10%, 10%-`;
            } else {
                targetBrightness = parseFloat(value);
            }

            if (isNaN(targetBrightness))
                return `Failed to parse value: ${value}\nExpected: 0.1, +0.1, 0.1-, 10%, +10%, 10%-`;

            monitor.setBrightness(targetBrightness);

            return `Set monitor ${monitor.modelData.name} brightness to ${+monitor.brightness.toFixed(2)}`;
        }

        target: "brightness"
    }

    component Monitor: QtObject {
        id: monitor

        required property ShellScreen modelData
        readonly property string busNum: root.ddcBuses[modelData.name] ?? ""
        readonly property bool isDdc: busNum !== ""
        readonly property bool isAppleDisplay: root.appleDisplayPresent && modelData.model.startsWith("StudioDisplay")
        property real brightness
        property int pendingDdc: -1 // Sent once the running ddcutil write finishes, so writes never overlap

        readonly property Process initProc: Process {
            stdout: StdioCollector {
                onStreamFinished: {
                    if (monitor.isAppleDisplay) {
                        const val = parseInt(text.trim());
                        monitor.brightness = val / 101;
                    } else {
                        const [, , , cur, max] = text.split(" ");
                        monitor.brightness = parseInt(cur) / parseInt(max);
                    }
                }
            }
        }

        readonly property Process writeProc: Process {
            onRunningChanged: {
                if (!running && monitor.pendingDdc >= 0)
                    monitor.writeDdc();
            }
        }

        function writeDdc(): void {
            // The DDC checks and the read-back verify more than double the time until the write lands
            writeProc.command = ["ddcutil", "-b", busNum, "--noverify", "--skip-ddc-checks", "setvcp", "10", pendingDdc];
            pendingDdc = -1;
            writeProc.running = true;
        }

        function setBrightness(value: real): void {
            value = Math.max(0, Math.min(1, value));
            const rounded = Math.round(value * 100);
            if (Math.round(brightness * 100) === rounded)
                return;

            brightness = value;

            if (isAppleDisplay) {
                Quickshell.execDetached(["asdbctl", "set", rounded]);
            } else if (isDdc) {
                pendingDdc = rounded;
                if (!writeProc.running)
                    writeDdc();
            } else {
                Quickshell.execDetached(["brightnessctl", "s", `${rounded}%`]);
            }
        }

        function step(direction: int): void {
            setBrightness(brightness + direction * GlobalConfig.services.brightnessIncrement);
        }

        function initBrightness(): void {
            if (isAppleDisplay)
                initProc.command = ["asdbctl", "get"];
            else if (isDdc)
                initProc.command = ["ddcutil", "-b", busNum, "getvcp", "10", "--brief"];
            else
                initProc.command = ["sh", "-c", "echo a b c $(brightnessctl g) $(brightnessctl m)"];

            initProc.running = true;
        }

        // Not onBusNumChanged, which runs before isDdc updates and so would read through brightnessctl
        onIsDdcChanged: initBrightness()
        Component.onCompleted: initBrightness()
    }
}
