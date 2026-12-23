pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import qs.components.misc
import qs.services

Scope {
    property alias lock: lock

    WlSessionLock {
        id: lock

        signal unlock

        onLockStateChanged: ShellState.locked = locked

        LockSurface {
            lock: lock
            pam: pam

            // Quickshell only signals locking, as it checks isLocked() after releasing the lock. The surfaces go with
            // the lock though, so check again then
            Component.onDestruction: ShellState.locked = lock.locked
        }
    }

    Pam {
        id: pam

        lock: lock
    }

    // qmllint disable unresolved-type
    CustomShortcut {
        // qmllint enable unresolved-type
        name: "lock"
        description: "Lock the current session"
        onPressed: lock.locked = true
    }

    // qmllint disable unresolved-type
    CustomShortcut {
        // qmllint enable unresolved-type
        name: "unlock"
        description: "Unlock the current session"
        onPressed: lock.unlock()
    }

    IpcHandler {
        function lock(): void {
            lock.locked = true;
        }

        function unlock(): void {
            lock.unlock();
        }

        function isLocked(): bool {
            return lock.locked;
        }

        target: "lock"
    }
}
