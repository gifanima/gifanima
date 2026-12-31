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
    toolTipSubText: "Área de trabalho"

    readonly property string overlayId: Plasmoid.configuration.overlayId
    readonly property string filePath: Plasmoid.configuration.filePath
    readonly property bool visOnDesk: Plasmoid.configuration.visibleOnDesktop
    readonly property bool isPaused: Plasmoid.configuration.paused
    readonly property bool isLocked: Plasmoid.configuration.locked
    readonly property bool isFlipped: Plasmoid.configuration.flipX
    readonly property bool isPixelArt: Plasmoid.configuration.pixelArt
    readonly property real gifOpacity: Math.max(0.15, Math.min(1.0, Plasmoid.configuration.gifOpacity))
    readonly property real gifSpeed: Math.max(0.25, Math.min(3.0, Plasmoid.configuration.gifSpeed))
    readonly property string sockPath: Plasmoid.configuration.sockPath

    function encodeFileUrl(p) {
        if (!p || p.length === 0) return "";
        return "file://" + p.split("/").map(function(seg) {
            return encodeURIComponent(seg);
        }).join("/");
    }

    readonly property string fileUrl: encodeFileUrl(filePath)

    function sendIpc(cmd) {
        if (!sockPath || sockPath.length === 0) return;
        const safeSock = sockPath.replace(/'/g, "'\\''");
        const safeCmd = cmd.replace(/'/g, "'\\''");
        ipcExec.connectSource(
            "python3 -c \"import socket; s=socket.socket(socket.AF_UNIX); s.settimeout(1.5); " +
            "s.connect('" + safeSock + "'); s.sendall(b'" + safeCmd + "\\n'); s.close()\""
        );
    }

    Plasma5Support.DataSource {
        id: ipcExec
        engine: "executable"
        connectedSources: []
        onNewData: function(sourceName, data) {
            disconnectSource(sourceName);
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
            text: root.isLocked ? "Destravar posição" : "Travar posição"
            icon.name: root.isLocked ? "changes-allow-symbolic" : "changes-prevent-symbolic"
            visible: root.overlayId.length > 0
            onTriggered: root.sendIpc("LOCK " + root.overlayId + " " + (root.isLocked ? "0" : "1"))
        },
        PlasmaCore.Action {
            text: "Espelhar"
            icon.name: "object-flip-horizontal-symbolic"
            visible: root.overlayId.length > 0
            onTriggered: root.sendIpc("FLIP " + root.overlayId)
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
        implicitWidth: 240
        implicitHeight: 240
        visible: root.visOnDesk && root.fileUrl.length > 0

        property real spawnScale: 0.42
        property real spawnOpacity: 0.0

        Component.onCompleted: {
            spawnAnim.start();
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

        opacity: root.visOnDesk ? (root.gifOpacity * container.spawnOpacity) : 0.0
        scale: container.spawnScale

        Behavior on opacity {
            NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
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
    }
}
