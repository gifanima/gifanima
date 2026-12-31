import QtQuick
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasma5support as Plasma5Support

PlasmoidItem {
    id: root

    // Completely transparent desktop item — no card, no border, no shadow
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: fullRepresentation
    compactRepresentation: null
    toolTipMainText: Plasmoid.configuration.name || "gifanima"
    toolTipSubText: "Arraste para mover • Scroll para redimensionar"

    readonly property string overlayId: Plasmoid.configuration.overlayId
    readonly property string filePath: Plasmoid.configuration.filePath
    readonly property bool visOnDesk: Plasmoid.configuration.visibleOnDesktop
    readonly property bool isPaused: Plasmoid.configuration.paused
    readonly property bool isFlipped: Plasmoid.configuration.flipX
    readonly property bool isPixelArt: Plasmoid.configuration.pixelArt
    readonly property real gifOpacity: Math.max(0.15, Math.min(1.0, Plasmoid.configuration.gifOpacity))
    readonly property real gifSpeed: Math.max(0.25, Math.min(3.0, Plasmoid.configuration.gifSpeed))
    readonly property real gifScale: Math.max(0.15, Math.min(3.5, Plasmoid.configuration.gifScale))
    readonly property string sockPath: Plasmoid.configuration.sockPath
    readonly property int widgetX: Plasmoid.configuration.widgetX
    readonly property int widgetY: Plasmoid.configuration.widgetY
    readonly property int widgetW: Math.max(24, Plasmoid.configuration.widgetW)
    readonly property int widgetH: Math.max(24, Plasmoid.configuration.widgetH)
    readonly property bool skipSpawnAnim: Plasmoid.configuration.skipSpawnAnim

    property real pendingScale: 0.0

    function encodeFileUrl(p) {
        if (!p || p.length === 0) return "";
        return "file://" + p.split("/").map(function(seg) {
            return encodeURIComponent(seg);
        }).join("/");
    }

    readonly property string fileUrl: encodeFileUrl(filePath)

    property int ipcSeq: 0

    function sendIpc(cmd) {
        if (!sockPath || sockPath.length === 0) return;
        const safeSock = sockPath.replace(/'/g, "'\\''");
        const safeCmd = cmd.replace(/'/g, "'\\''");
        root.ipcSeq++;
        ipcExec.connectSource(
            "python3 -c \"import socket; s=socket.socket(socket.AF_UNIX); s.settimeout(1.5); " +
            "s.connect('" + safeSock + "'); s.sendall(b'" + safeCmd + "\\n'); s.close()\" # " + root.ipcSeq
        );
    }

    function findAppletContainer() {
        var p = root.parent;
        for (var i = 0; i < 8 && p; i++) {
            if (typeof p.dragActive === "boolean" && typeof p.editMode === "boolean") {
                return p;
            }
            p = p.parent;
        }
        return null;
    }

    onIsPausedChanged: {
        if (!root.isPaused && root.visOnDesk) {
            anim.paused = false;
            anim.playing = true;
        }
    }

    onVisOnDeskChanged: {
        if (root.visOnDesk && !root.isPaused) {
            anim.paused = false;
            anim.playing = true;
        }
    }

    Plasma5Support.DataSource {
        id: ipcExec
        engine: "executable"
        connectedSources: []
        onNewData: function(sourceName, data) {
            disconnectSource(sourceName);
        }
    }

    Timer {
        id: scaleDebounce
        interval: 140
        repeat: false
        onTriggered: {
            if (root.overlayId.length > 0 && root.pendingScale > 0) {
                root.sendIpc("SCALE " + root.overlayId + " " + root.pendingScale.toFixed(3));
            }
        }
    }

    function hideNativeRemove() {
        var a = Plasmoid.internalAction("remove");
        if (a) {
            a.visible = false;
            a.enabled = false;
        }
        Plasmoid.removeInternalAction("remove");
    }

    Component.onCompleted: {
        hideNativeRemove();
    }

    Connections {
        target: Plasmoid
        function onContextualActionsAboutToShow() {
            root.hideNativeRemove();
        }
    }

    Plasmoid.contextualActions: [
        PlasmaCore.Action {
            text: root.isPaused ? "Retomar GIF" : "Pausar GIF"
            icon.name: root.isPaused ? "media-playback-start-symbolic" : "media-playback-pause-symbolic"
            visible: root.overlayId.length > 0
            onTriggered: root.sendIpc("PAUSE " + root.overlayId + " " + (root.isPaused ? "0" : "1"))
        },
        PlasmaCore.Action {
            text: "Espelhar"
            icon.name: "object-flip-horizontal-symbolic"
            visible: root.overlayId.length > 0
            onTriggered: root.sendIpc("FLIP " + root.overlayId)
        },
        PlasmaCore.Action {
            text: "Centralizar"
            icon.name: "align-horizontal-center-symbolic"
            visible: root.overlayId.length > 0
            onTriggered: root.sendIpc("CENTER " + root.overlayId)
        },
        PlasmaCore.Action {
            text: "Sobrepor todas as janelas"
            icon.name: "gifanima-layers-symbolic"
            onTriggered: root.sendIpc("SET_OPT always_on_top 1")
        },
        PlasmaCore.Action {
            text: "Abrir gifanima"
            icon.name: "io.github.gifanima"
            onTriggered: root.sendIpc("SHOW")
        },
        PlasmaCore.Action {
            text: "Remover GIF"
            icon.name: "user-trash-symbolic"
            visible: root.overlayId.length > 0
            onTriggered: root.sendIpc("REMOVE " + root.overlayId)
        }
    ]

    fullRepresentation: Item {
        id: container
        implicitWidth: root.widgetW
        implicitHeight: root.widgetH
        visible: root.visOnDesk && root.fileUrl.length > 0

        property real spawnScale: root.skipSpawnAnim ? 1.0 : 0.42
        property real spawnOpacity: root.skipSpawnAnim ? 1.0 : 0.0
        property bool userDragging: false

        Component.onCompleted: {
            root.hideNativeRemove();
            if (root.skipSpawnAnim) {
                spawnScale = 1.0;
                spawnOpacity = 1.0;
            } else {
                spawnAnim.start();
            }
        }

        ParallelAnimation {
            id: spawnAnim
            NumberAnimation {
                target: container
                property: "spawnScale"
                from: 0.42; to: 1.0
                duration: 280
                easing.type: Easing.OutBack
                easing.overshoot: 1.35
            }
            NumberAnimation {
                target: container
                property: "spawnOpacity"
                from: 0.0; to: 1.0
                duration: 200
                easing.type: Easing.OutCubic
            }
        }

        opacity: root.visOnDesk ? (root.gifOpacity * container.spawnOpacity * (container.userDragging ? 0.88 : 1.0)) : 0.0
        scale: container.spawnScale * (container.userDragging ? 1.03 : 1.0)

        Behavior on opacity {
            NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
        }
        Behavior on scale {
            NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
        }

        AnimatedImage {
            id: anim
            anchors.fill: parent
            source: root.visOnDesk ? root.fileUrl : ""
            fillMode: Image.PreserveAspectFit
            playing: root.visOnDesk && !root.isPaused
            paused: root.isPaused || !root.visOnDesk
            speed: root.gifSpeed
            smooth: !root.isPixelArt
            mipmap: !root.isPixelArt
            asynchronous: true
            cache: false

            transform: Scale {
                origin.x: anim.width / 2
                origin.y: anim.height / 2
                xScale: root.isFlipped ? -1 : 1
                Behavior on xScale {
                    NumberAnimation { duration: 220; easing.type: Easing.InOutCubic }
                }
            }
        }

        MouseArea {
            id: dragArea
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
            hoverEnabled: true
            preventStealing: true
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor

            property Item host: null
            property real startHostX: 0
            property real startHostY: 0
            property real pressParentX: 0
            property real pressParentY: 0
            property real pressSceneX: 0
            property real pressSceneY: 0
            property bool moved: false

            onPressed: function(mouse) {
                if (root.isLocked || root.overlayId.length === 0) {
                    mouse.accepted = false;
                    return;
                }
                host = root.findAppletContainer();
                moved = false;
                if (host && host.parent) {
                    startHostX = host.x;
                    startHostY = host.y;
                    var p = mapToItem(host.parent, mouse.x, mouse.y);
                    pressParentX = p.x;
                    pressParentY = p.y;
                } else {
                    startHostX = root.widgetX;
                    startHostY = root.widgetY;
                    var g = mapToGlobal(mouse.x, mouse.y);
                    pressSceneX = g.x;
                    pressSceneY = g.y;
                }
                container.userDragging = true;
            }

            onPositionChanged: function(mouse) {
                if (!pressed || !container.userDragging) return;
                var dx = 0, dy = 0;
                if (host && host.parent) {
                    var p = mapToItem(host.parent, mouse.x, mouse.y);
                    dx = p.x - pressParentX;
                    dy = p.y - pressParentY;
                    if (Math.abs(dx) >= 4 || Math.abs(dy) >= 4) moved = true;
                    if (moved) {
                        host.x = startHostX + dx;
                        host.y = startHostY + dy;
                    }
                } else {
                    var g = mapToGlobal(mouse.x, mouse.y);
                    dx = g.x - pressSceneX;
                    dy = g.y - pressSceneY;
                    if (Math.abs(dx) >= 4 || Math.abs(dy) >= 4) moved = true;
                }
            }

            onReleased: function(mouse) {
                if (!container.userDragging) return;
                container.userDragging = false;
                if (!moved) {
                    if (host) {
                        host.x = startHostX;
                        host.y = startHostY;
                    }
                    host = null;
                    return;
                }
                var nx = startHostX;
                var ny = startHostY;
                if (host && host.parent) {
                    nx = Math.round(host.x);
                    ny = Math.round(host.y);
                } else {
                    var g = mapToGlobal(mouse.x, mouse.y);
                    nx = Math.round(startHostX + (g.x - pressSceneX));
                    ny = Math.round(startHostY + (g.y - pressSceneY));
                }
                host = null;
                moved = false;
                root.sendIpc("MOVE " + root.overlayId + " " + nx + " " + ny);
            }

            onCanceled: {
                container.userDragging = false;
                if (host && moved) {
                    host.x = startHostX;
                    host.y = startHostY;
                }
                host = null;
                moved = false;
            }

            onWheel: function(wheel) {
                if (root.isLocked || root.overlayId.length === 0) {
                    wheel.accepted = false;
                    return;
                }
                wheel.accepted = true;
                var step = wheel.angleDelta.y > 0 ? 1.08 : (1.0 / 1.08);
                var base = root.pendingScale > 0 ? root.pendingScale : root.gifScale;
                root.pendingScale = Math.max(0.15, Math.min(3.5, base * step));
                scaleDebounce.restart();
            }
        }
    }
}
