pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.modules.nexus.common

PageBase {
    id: root

    title: Tr.tr("Lock screen")
    isSubPage: true

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        // General
        SectionHeader {
            first: true
            text: Tr.tr("General")
        }

        ToggleRow {
            first: true
            text: Tr.tr("Wallpaper background")
            subtext: Tr.tr("Show the wallpaper instead of a blurred capture of the screen")
            checked: Config.lock.useWallpaper
            onToggled: GlobalConfig.lock.useWallpaper = checked
        }

        ToggleRow {
            text: Tr.tr("Recolour logo")
            subtext: Tr.tr("Tint the system logo with the colour scheme")
            checked: Config.lock.recolourLogo
            onToggled: GlobalConfig.lock.recolourLogo = checked
        }

        ToggleRow {
            text: Tr.tr("Hide notifications")
            subtext: Tr.tr("Keep notifications hidden until unlocked")
            checked: Config.lock.hideNotifs
            onToggled: GlobalConfig.lock.hideNotifs = checked
        }

        ToggleRow {
            last: true
            text: Tr.tr("Power controls")
            subtext: Tr.tr("Show power buttons when hovering the system stats")
            checked: GlobalConfig.lock.enableSessionControls
            onToggled: GlobalConfig.lock.enableSessionControls = checked
        }

        // Fingerprint
        SectionHeader {
            text: Tr.tr("Fingerprint")
        }

        ToggleRow {
            first: true
            last: !GlobalConfig.lock.enableFprint
            text: Tr.tr("Fingerprint unlock")
            checked: GlobalConfig.lock.enableFprint
            onToggled: GlobalConfig.lock.enableFprint = checked
        }

        StepperRow {
            visible: GlobalConfig.lock.enableFprint
            last: true
            label: Tr.tr("Attempts")
            subtext: Tr.tr("Failed scans before a password is required")
            value: GlobalConfig.lock.maxFprintTries
            from: 1
            to: 10
            onMoved: v => GlobalConfig.lock.maxFprintTries = v
        }

        // Face
        SectionHeader {
            text: Tr.tr("Face")
        }

        ToggleRow {
            first: true
            last: !GlobalConfig.lock.enableHowdy
            text: Tr.tr("Face unlock")
            // TRANSLATORS: Howdy is the name of a face recognition program, leave it untranslated
            subtext: Tr.tr("Uses Howdy; press Enter with an empty password to scan")
            checked: GlobalConfig.lock.enableHowdy
            onToggled: GlobalConfig.lock.enableHowdy = checked
        }

        ToggleRow {
            visible: GlobalConfig.lock.enableHowdy
            text: Tr.tr("Scan on wake")
            subtext: Tr.tr("Start a face scan when the screen wakes")
            checked: GlobalConfig.lock.triggerHowdyOnWake
            onToggled: GlobalConfig.lock.triggerHowdyOnWake = checked
        }

        StepperRow {
            visible: GlobalConfig.lock.enableHowdy
            last: true
            label: Tr.tr("Attempts")
            subtext: Tr.tr("Failed scans before a password is required")
            value: GlobalConfig.lock.maxHowdyTries
            from: 1
            to: 10
            onMoved: v => GlobalConfig.lock.maxHowdyTries = v
        }
    }
}
