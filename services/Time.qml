pragma Singleton

import QtQuick
import Quickshell
import Caelestia.I18n

Singleton {
    id: root

    property int refCount: 0
    property date minuteDate: clock.date
    property date dayDate: clock.date

    readonly property string timeStr: Tr.formatDateTime(minuteDate, Units.twelveHourClock ? "hh:mm:A" : "hh:mm")
    readonly property list<string> timeComponents: timeStr.split(":")
    readonly property string hourStr: timeComponents[0] ?? ""
    readonly property string minuteStr: timeComponents[1] ?? ""
    readonly property string amPmStr: timeComponents[2] ?? ""

    function format(fmt: string): string {
        return Tr.formatDateTime(clock.date, fmt);
    }

    function formatDate(fmt: string): string {
        return Tr.formatDateTime(dayDate, fmt);
    }

    SystemClock {
        id: clock

        precision: root.refCount > 0 ? SystemClock.Seconds : SystemClock.Minutes
        onDateChanged: {
            const d = clock.date;
            if (d.getMinutes() !== root.minuteDate.getMinutes() || d.getHours() !== root.minuteDate.getHours() || d.getDate() !== root.minuteDate.getDate())
                root.minuteDate = d;
            if (d.getDate() !== root.dayDate.getDate() || d.getMonth() !== root.dayDate.getMonth() || d.getFullYear() !== root.dayDate.getFullYear())
                root.dayDate = d;
        }
    }
}
