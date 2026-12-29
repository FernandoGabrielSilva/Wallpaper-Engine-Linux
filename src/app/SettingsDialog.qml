import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: root
    title: "Configurações"
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 620
    height: 740
    standardButtons: Dialog.Close

    function loadMonitorOptions() {
        const out = monitorCombo.currentText
        if (!out) return
        const o = daemon.monitorOptions(out)
        monScalingCombo.currentIndex = monScalingCombo.indexOfValue(o.scaling || "fit")
        monFpsField.value = o.fps || 0
        monVolumeField.value = o.volume === undefined ? 100 : o.volume
        monMuteSwitch.checked = !!o.muted
    }

    onOpened: {
        monitorCombo.model = daemon.monitors
        loadMonitorOptions()
        batterySwitch.checked = !!daemon.settings.pauseOnBattery
        fsAppsField.text = daemon.settings.pauseOnFullscreenApps || ""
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
        renderEngineCombo.currentIndex = renderEngineCombo.indexOfValue(s.renderEngine || "native")
        nativeEngineField.text = s.nativeEngineBinary || ""
        pauseMaxSwitch.checked = !!s.pauseOnMaximized
        fsModeField.value = s.fullscreenMode || 1
        fpsBatteryField.value = s.fpsOnBattery || 0
        idlePauseField.value = s.idlePauseSeconds || 0
        pauseLockSwitch.checked = !!s.pauseOnLock
        audioDeviceField.text = s.audioDevice || ""
        automuteSwitch.checked = !!s.automuteOthers
        sensitivityField.value = Math.round((s.audioSensitivity === undefined ? 1.0 : s.audioSensitivity) * 100)
        traySwitch.checked = s.showTrayIcon === undefined ? true : !!s.showTrayIcon
        startSystemSwitch.checked = !!s.startWithSystem
        startBgSwitch.checked = s.startInBackground === undefined ? true : !!s.startInBackground
        restoreStartupSwitch.checked = s.restoreOnStartup === undefined ? true : !!s.restoreOnStartup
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

                Label { text: "Motor de renderização"; font.bold: true; color: "#f2f4f8" }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Render engine"; color: "#9aa4b2"; Layout.preferredWidth: 130 }
                    ComboBox { id: renderEngineCombo; model: ["native", "external"]; textRole: ""; valueRole: ""; Layout.fillWidth: true
                        function indexOfValue(v) { for (var i=0;i<model.length;i++) if (model[i]===v) return i; return -1 }
                    }
                }
                Label { text: "Binário do motor nativo (opcional)"; color: "#9aa4b2"; font.pixelSize: 11 }
                TextField { id: nativeEngineField; Layout.fillWidth: true; color: "#eef2f7"; placeholderText: "lwe-engine (auto)" }

                Label { text: "Comportamento"; font.bold: true; color: "#f2f4f8" }
                Switch {
                    id: pauseSwitch
                    text: "Pausar em fullscreen (Hyprland IPC)"
                    ToolTip.visible: hovered
                    ToolTip.text: "Requer Hyprland. Pausa apenas processos gerenciados pelo app; instâncias externas via handoff não podem ser pausadas."
                }
                Label { text: "Apps que pausam em fullscreen (classes, uma por linha; vazio = todos)"; color: "#9aa4b2"; font.pixelSize: 11 }
                TextArea { id: fsAppsField; Layout.fillWidth: true; Layout.preferredHeight: 56; color: "#eef2f7"; wrapMode: TextEdit.NoWrap; placeholderText: "steam\nmpv" }
                Switch {
                    id: batterySwitch
                    text: "Pausar na bateria (detectado via sysfs)"
                    ToolTip.visible: hovered
                    ToolTip.text: "Verifica /sys/class/power_supply a cada 5s. Sem bateria (desktop) nunca pausa por este motivo."
                }
                Switch {
                    id: hotplugSwitch
                    text: "Restaurar/parar wallpapers em hotplug de monitores"
                }
                Switch {
                    id: restartSwitch
                    text: "Reiniciar automaticamente engine que travar (até 3 tentativas)"
                }
                Switch { id: pauseMaxSwitch; text: "Pausar quando janela maximizada (Hyprland)" }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Fullscreen mode (1=any,2=max)" ; color: "#9aa4b2"; Layout.preferredWidth: 190 }
                    SpinBox { id: fsModeField; from: 1; to: 2; Layout.fillWidth: true }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "FPS na bateria (0 = não limitar)"; color: "#9aa4b2"; Layout.preferredWidth: 190 }
                    SpinBox { id: fpsBatteryField; from: 0; to: 240; Layout.fillWidth: true }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Pausar por idle (segundos, 0=off)"; color: "#9aa4b2"; Layout.preferredWidth: 210 }
                    SpinBox { id: idlePauseField; from: 0; to: 86400; Layout.fillWidth: true }
                }
                Switch { id: pauseLockSwitch; text: "Pausar ao bloquear sessão" }
                Label { text: "Dispositivo de áudio (vazio = padrão)"; color: "#9aa4b2"; font.pixelSize: 11 }
                TextField { id: audioDeviceField; Layout.fillWidth: true; color: "#eef2f7" }
                Switch { id: automuteSwitch; text: "Silenciar wallpaper quando outro app tocar áudio" }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Sensibilidade de áudio (%)"; color: "#9aa4b2"; Layout.preferredWidth: 190 }
                    SpinBox { id: sensitivityField; from: 0; to: 400; Layout.fillWidth: true }
                }
                Label { text: "Aplicativo"; font.bold: true; color: "#f2f4f8" }
                Switch { id: traySwitch; text: "Mostrar ícone na bandeja" }
                Switch { id: startSystemSwitch; text: "Iniciar com o sistema" }
                Switch { id: startBgSwitch; text: "Iniciar em segundo plano" }
                Switch { id: restoreStartupSwitch; text: "Restaurar wallpapers ao iniciar" }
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

                Label { text: "Por monitor (sobrescreve vídeo/áudio global)"; font.bold: true; color: "#f2f4f8" }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Output"; color: "#9aa4b2"; Layout.preferredWidth: 130 }
                    ComboBox {
                        id: monitorCombo
                        Layout.fillWidth: true
                        onCurrentTextChanged: loadMonitorOptions()
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Scaling"; color: "#9aa4b2"; Layout.preferredWidth: 130 }
                    ComboBox { id: monScalingCombo; model: ["default", "fit", "fill", "stretch"]; Layout.fillWidth: true }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Limite de FPS (0 = global)"; color: "#9aa4b2"; Layout.preferredWidth: 190 }
                    SpinBox { id: monFpsField; from: 0; to: 240; Layout.fillWidth: true }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: "Volume (%)"; color: "#9aa4b2"; Layout.preferredWidth: 190 }
                    SpinBox { id: monVolumeField; from: 0; to: 100; Layout.fillWidth: true }
                }
                Switch { id: monMuteSwitch; text: "Silenciar áudio neste monitor" }
                Button {
                    text: "Salvar opções do monitor"
                    enabled: !!monitorCombo.currentText
                    onClicked: {
                        const ok = daemon.setMonitorOptions(monitorCombo.currentText, {
                            "customOptions": true,
                            "scaling": monScalingCombo.currentText,
                            "fps": monFpsField.value,
                            "volume": monVolumeField.value,
                            "muted": monMuteSwitch.checked
                        })
                        statusLabel.text = ok ? ("Opções salvas para " + monitorCombo.currentText) : "Falha ao salvar"
                    }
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
                        "nativeEngineBinary": nativeEngineField.text.trim(),
                        "renderEngine": renderEngineCombo.currentText,
                        "assetsDir": assetsField.text.trim(),
                        "workshopRoots": rootsField.text,
                        "scalingMode": scalingCombo.currentText,
                        "fpsLimit": fpsField.value,
                        "volume": volumeField.value,
                        "muted": muteSwitch.checked,
                        "noAudioProcessing": noAudioSwitch.checked,
                        "pauseOnFullscreen": pauseSwitch.checked,
                        "pauseOnFullscreenApps": fsAppsField.text,
                        "pauseOnMaximized": pauseMaxSwitch.checked,
                        "fullscreenMode": fsModeField.value,
                        "pauseOnBattery": batterySwitch.checked,
                        "fpsOnBattery": fpsBatteryField.value,
                        "idlePauseSeconds": idlePauseField.value,
                        "pauseOnLock": pauseLockSwitch.checked,
                        "audioDevice": audioDeviceField.text.trim(),
                        "automuteOthers": automuteSwitch.checked,
                        "audioSensitivity": sensitivityField.value / 100.0,
                        "restoreOnHotplug": hotplugSwitch.checked,
                        "autoRestartEngine": restartSwitch.checked,
                        "transition": transitionField.text.trim(),
                        "transitionDurationMs": durationField.value,
                        "transitionMode": modeCombo.currentText,
                        "showTrayIcon": traySwitch.checked,
                        "startWithSystem": startSystemSwitch.checked,
                        "startInBackground": startBgSwitch.checked,
                        "restoreOnStartup": restoreStartupSwitch.checked
                    })
                    statusLabel.text = ok ? "Configurações salvas" : "Falha ao salvar"
                }
            }
        }
    }
}
