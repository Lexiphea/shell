import QtQuick
import QtQuick.Controls
import Caelestia.Config
import qs.components

StackView {
    id: root

    required property NexusState nState
    default property list<SubPage> pages // The first one is the page itself
    readonly property int animMovement: Tokens.padding.extraExtraLarge * 2

    function openSubPage(subPage: var, immediate: bool): void {
        const entry = pages.find(p => p.name === subPage.name);
        if (entry) {
            push(entry.page, Object.assign({
                nState,
                isSubPage: true
            }, subPage.props), immediate ? StackView.Immediate : StackView.PushTransition);
        } else {
            console.warn(logCat, "Attempted to open unknown sub-page", subPage.name);
            nState.subPages.pop(); // Nothing was pushed for it, so there is no page to close
        }
    }

    clip: busy

    Component.onCompleted: {
        push(pages[0].page, {
            nState
        }, StackView.Immediate);
        for (const subPage of nState.subPages)
            openSubPage(subPage, true);
    }

    pushEnter: Transition {
        SequentialAnimation {
            PropertyAction {
                property: "opacity"
                value: 0
            }
            PauseAnimation {
                duration: Tokens.anim.durations.expressiveDefaultEffects
            }
            ParallelAnimation {
                Anim {
                    property: "opacity"
                    to: 1
                    type: Anim.SlowEffects
                }
                Anim {
                    property: "x"
                    from: root.animMovement
                    to: 0
                    type: Anim.SlowEffects
                }
            }
        }
    }

    pushExit: Transition {
        Anim {
            property: "opacity"
            to: 0
            type: Anim.DefaultEffects
        }
    }

    popEnter: Transition {
        SequentialAnimation {
            PropertyAction {
                property: "opacity"
                value: 0
            }
            PauseAnimation {
                duration: Tokens.anim.durations.expressiveDefaultEffects
            }
            ParallelAnimation {
                Anim {
                    property: "opacity"
                    to: 1
                    type: Anim.SlowEffects
                }
                Anim {
                    property: "x"
                    from: -root.animMovement
                    to: 0
                    type: Anim.SlowEffects
                }
            }
        }
    }

    popExit: Transition {
        Anim {
            property: "opacity"
            to: 0
            type: Anim.DefaultEffects
        }
    }

    LoggingCategory {
        id: logCat

        name: "caelestia.nexus"
        defaultLogLevel: LoggingCategory.Info
    }

    Connections {
        function onSubPageOpened(subPage: var): void {
            root.openSubPage(subPage, false);
        }

        function onSubPageClosed(): void {
            if (root.depth < root.nState.subPages.length) {
                console.log(logCat, "Attempted to close page while depth < stack depth. Ignoring.");
                return;
            }
            root.pop();
        }

        target: root.nState
    }
}
