import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: root
    title: "Configurações"
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 580
    height: 620
    standardButtons: Dialog.Close

    onOpened: {
        const s = daemon.settings
        engineField.text = s.engineBinary || ""
        assetsField.text = s.assetsDir || ""
        rootsField.text = s.workshopRoots || ""
        scalingCombo.currentIndex = scalingCombo.indexOfValue(s.scalingMode || "fit")
        fpsField.value = s.fpsLimit || 0
        volumeField.value = s.volume === undefined ? 100 : s.volume
        muteSwitch.checked = !!s.muted
        noAudioSwitch.checked = !!s.noAudioProcessing
        pauseSwitch.checked = !!s.pauseOnFullscreen
        hotplugSwitch.checked = s.restoreOnHotplug === undefined ? true : !!s.restoreOnHotplug
        restartSwitch.checked = !!s.autoRestartEngine
        transitionField.text = s.transition || "fade"
        durationField.value = s.transitionDurationMs === undefined ? 1000 : s.transitionDurationMs
        modeCombo.currentIndex = modeCombo.indexOfValue(s.transitionMode || "freeze")
        statusLabel.text = ""
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            ColumnLayout {
                width: root.width - 48
                spacing: 8

                Label { text: "Engine"; font.bold: true; color: "#f2f4f8" }
                Label { text: "Binário do motor"; color: "#9aa4b2"; font.pixelSize: 11 }
                TextField { id: engineField; Layout.fillWidth: true; color: "#eef2f7" }
                Label { text: "Diretório de assets (opcional)"; color: "#9aa4b2"; font.pixelSize: 11 }
                TextField { id: assetsField; Layout.fillWidth: true; color: "#eef2f7" }
                Label { text: "Raízes da Steam Workshop (uma por linha)"; color: "#9aa4b2"; font.pixelSize: 11 }
                TextArea { id: rootsField; Layout.fillWidth: true; Layout.preferredHeight: 70; color: "#eef2f7"; wrapMode: TextEdit.NoWrap }

                Label { text: "Vídeo e áudio"; font.bold: true; color: "#f2f4f8" }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Scaling"; color: "#9aa4b2"; Layout.preferredWidth: 110 }
                    ComboBox { id: scalingCombo; model: ["default", "fit", "fill", "stretch"]; Layout.fillWidth: true }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Limite de FPS (0 = display)"; color: "#9aa4b2"; Layout.preferredWidth: 190 }
                    SpinBox { id: fpsField; from: 0; to: 240; Layout.fillWidth: true }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Volume (%)"; color: "#9aa4b2"; Layout.preferredWidth: 190 }
                    SpinBox { id: volumeField; from: 0; to: 100; Layout.fillWidth: true }
                }
                Switch { id: muteSwitch; text: "Silenciar áudio" }
                Switch { id: noAudioSwitch; text: "Desativar processamento de áudio (visualizador fica zerado)" }

                Label { text: "Comportamento"; font.bold: true; color: "#f2f4f8" }
                Switch {
                    id: pauseSwitch
                    text: "Pausar em fullscreen (Hyprland IPC)"
                    ToolTip.visible: hovered
                    ToolTip.text: "Requer Hyprland. Pausa apenas processos gerenciados pelo app; instâncias externas via handoff não podem ser pausadas."
                }
                Switch {
                    id: hotplugSwitch
                    text: "Restaurar/parar wallpapers em hotplug de monitores"
                }
                Switch {
                    id: restartSwitch
                    text: "Reiniciar automaticamente engine que travar (até 3 tentativas)"
                }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Transição"; color: "#9aa4b2"; Layout.preferredWidth: 130 }
                    TextField { id: transitionField; Layout.fillWidth: true; color: "#eef2f7" }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Duração (ms)"; color: "#9aa4b2"; Layout.preferredWidth: 130 }
                    SpinBox { id: durationField; from: 0; to: 10000; stepSize: 100; Layout.fillWidth: true }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Modo da transição"; color: "#9aa4b2"; Layout.preferredWidth: 130 }
                    ComboBox { id: modeCombo; model: ["freeze", "continue"]; Layout.fillWidth: true }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Label { id: statusLabel; Layout.fillWidth: true; color: "#9aa4b2" }
            Button {
                text: "Salvar"
                onClicked: {
                    const ok = daemon.updateSettings({
                        "engineBinary": engineField.text.trim(),
                        "assetsDir": assetsField.text.trim(),
                        "workshopRoots": rootsField.text,
                        "scalingMode": scalingCombo.currentText,
                        "fpsLimit": fpsField.value,
                        "volume": volumeField.value,
                        "muted": muteSwitch.checked,
                        "noAudioProcessing": noAudioSwitch.checked,
                        "pauseOnFullscreen": pauseSwitch.checked,
                        "restoreOnHotplug": hotplugSwitch.checked,
                        "autoRestartEngine": restartSwitch.checked,
                        "transition": transitionField.text.trim(),
                        "transitionDurationMs": durationField.value,
                        "transitionMode": modeCombo.currentText
                    })
                    statusLabel.text = ok ? "Configurações salvas" : "Falha ao salvar"
                }
            }
        }
    }
}
