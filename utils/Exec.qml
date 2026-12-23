pragma Singleton

import Quickshell
import Quickshell.Io // qmllint disable unused-imports
import Caelestia.Services

Singleton {
    // Set by systemd for processes it starts as a unit
    readonly property bool inSystemdUnit: !!Quickshell.env("INVOCATION_ID")

    // Launch an app as its own transient service. When the shell runs as a systemd service, a plain
    // execDetached child stays in the service's cgroup, so restarting the shell kills the app too.
    // A service also gets the session's environment rather than the shell's service-only variables
    function app(command: list<string>, workingDirectory: var): void {
        const cmd = inSystemdUnit ? ["systemd-run", "--user", "--collect", "--quiet", "--same-dir", "--property=ExitType=cgroup", "--expand-environment=no", "--", ...command] : command;
        // The object form's type is registered by Quickshell.Io
        Quickshell.execDetached(workingDirectory ? {
            command: cmd,
            workingDirectory
        } : cmd);
    }

    // Runs a command from the config: session actions (e.g. suspend, logout) go to the session manager,
    // anything else is launched
    function run(command: list<string>): void {
        if (!SessionManager.exec(command))
            app(command);
    }

    // Commands are edited as one line of text and stored as argument lists
    function toText(command: var): string {
        return Array.from(command ?? []).join(" ");
    }

    function fromText(text: string): list<string> {
        return text.trim().split(/\s+/).filter(Boolean);
    }
}
