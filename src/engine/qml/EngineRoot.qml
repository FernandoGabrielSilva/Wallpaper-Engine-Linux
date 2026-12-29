import QtQuick
import QtQuick.Window
import QtMultimedia

Window {
    id: root
    visible: true
    color: "black"
    width: 1280
    height: 720

    property string sourceUrl: String(engineSource)
    property string kind: String(engineType)
    property bool paused: Boolean(enginePaused)
    property real volume: Number(engineVolume)
    property bool muted: Boolean(engineMuted)
    property string scaling: String(engineScaling)
    property real fxBrightness: 1.0
    property real fxContrast: 1.0
    property real fxSaturation: 1.0

    property real mouseNormX: 0.5
    property real mouseNormY: 0.5

    Rectangle {
        anchors.fill: parent
        color: "black"

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.NoButton
            onPositionChanged: (mouse) => {
                root.mouseNormX = width > 0 ? mouse.x / width : 0.5
                root.mouseNormY = height > 0 ? mouse.y / height : 0.5
            }
        }

        Image {
            id: img
            anchors.fill: parent
            visible: root.kind === "image"
            source: visible ? root.sourceUrl : ""
            fillMode: root.scaling === "stretch" ? Image.Stretch
                    : root.scaling === "fit" ? Image.PreserveAspectFit
                    : Image.PreserveAspectCrop
            asynchronous: true
            cache: true
        }

        VideoOutput {
            id: videoOut
            anchors.fill: parent
            visible: root.kind === "video"
            fillMode: root.scaling === "stretch" ? VideoOutput.Stretch
                    : root.scaling === "fit" ? VideoOutput.PreserveAspectFit
                    : VideoOutput.PreserveAspectCrop
        }

        MediaPlayer {
            id: player
            source: root.kind === "video" ? root.sourceUrl : ""
            videoOutput: videoOut
            audioOutput: AudioOutput {
                id: audioOut
                volume: root.muted ? 0 : root.volume
                muted: root.muted
                Behavior on volume { NumberAnimation { duration: 250; easing.type: Easing.InOutQuad } }
            }
            loops: MediaPlayer.Infinite
            playbackRate: 1.0
            onErrorOccurred: (error, errorString) => console.log("lwe-engine video error:", error, errorString)
        }

        Loader {
            id: webLoader
            anchors.fill: parent
            active: root.kind === "web"
            visible: active
            source: active ? "WebView.qml" : ""
            onLoaded: if (item) item.pageUrl = root.sourceUrl
        }

        Item {
            id: sceneRoot
            anchors.centerIn: parent
            visible: root.kind === "scene"
            width: sceneWidth
            height: sceneHeight
            scale: Math.min(parent.width / Math.max(1, width), parent.height / Math.max(1, height))
            Repeater {
                model: sceneLayers
                delegate: Image {
                    x: modelData.x || 0
                    y: modelData.y || 0
                    width: modelData.width || 0
                    height: modelData.height || 0
                    visible: modelData.visible !== false
                    opacity: modelData.opacity !== undefined ? modelData.opacity : 1.0
                    rotation: modelData.rotation || 0
                    scale: modelData.scale !== undefined ? modelData.scale : 1.0
                    source: modelData.image || ""
                    fillMode: Image.Stretch
                    asynchronous: true
                    cache: true
                    smooth: true
                    mipmap: true
                }
            }
        }

        Text {
            anchors.centerIn: parent
            visible: (root.kind !== "image" && root.kind !== "video" && root.kind !== "web" && root.kind !== "scene")
                     || (root.kind === "scene" && (typeof sceneLayers === "undefined" || !sceneLayers || sceneLayers.length === 0))
            color: "#aaaaaa"
            text: root.kind === "scene"
                  ? ("Scene: diagnóstico técnico\n" + (typeof sceneStatus !== "undefined" ? sceneStatus : "sem camadas renderizáveis")
                     + "\n\nFonte: " + root.sourceUrl
                     + "\n\nBunk: scene.pkg com effects/util layers; decoder TEX incompleto para alguns TEXB layouts.")
                  : "Formato não suportado pelo motor nativo\n" + root.sourceUrl
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            width: parent.width * 0.8
        }
    }

    function applyProperties(propsJson) {
        if (root.kind === "web" && webLoader.item) webLoader.item.applyProperties(propsJson)
    }

    function applyEffects(fxJson) {
        try {
            const fx = JSON.parse(fxJson)
            root.fxBrightness = fx.brightness !== undefined ? Number(fx.brightness) : 1.0
            root.fxContrast = fx.contrast !== undefined ? Number(fx.contrast) : 1.0
            root.fxSaturation = fx.saturation !== undefined ? Number(fx.saturation) : 1.0
        } catch (e) { console.log("bad effects json", e) }
    }

    function pushMpris(title, artist, album, status) {
        if (root.kind === "web" && webLoader.item && webLoader.item.pushMpris) {
            webLoader.item.pushMpris(title, artist, album, status)
        }
    }

    function pushAudio(bands) {
        if (root.kind === "web" && webLoader.item && webLoader.item.pushAudio) {
            webLoader.item.pushAudio(bands)
        }
    }

    onPausedChanged: {
        if (root.kind === "video") {
            if (root.paused) player.pause(); else player.play();
        }
        if (root.kind === "web" && webLoader.item) {
            webLoader.item.setPaused(root.paused);
        }
    }

    Component.onCompleted: {
        if (root.kind === "video") player.play();
        if (typeof engineInitialPropertiesJson !== "undefined" && engineInitialPropertiesJson && engineInitialPropertiesJson !== "{}") {
            applyProperties(engineInitialPropertiesJson)
        }
        if (typeof engineEffectsJson !== "undefined" && engineEffectsJson && engineEffectsJson !== "") {
            applyEffects(engineEffectsJson)
        }
    }
}
