import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQml.Models
import QtQuick.Dialogs

ApplicationWindow {
    id: root
    width: 1100
    height: 720
    visible: true
    title: "Linux Wallpaper Engine"
    color: "#14161a"

    onClosing: function(close) {
        if (daemon.settings.closeToTray && daemon.settings.showTrayIcon) {
            close.accepted = false
            root.hide()
        } else {
            close.accepted = true
            Qt.quit()
        }
    }

    onVisibilityChanged: function() {
        if (root.visibility === ApplicationWindow.Minimized && daemon.settings.minimizeToTray && daemon.settings.showTrayIcon) {
            root.hide()
        }
    }

    property string selectedPath: ""
    property string selectedTitle: ""
    property string selectedPreview: ""
    property string selectedType: ""

    property string searchText: ""
    property string filterType: "all"
    property bool onlyFavorites: false

    onSearchTextChanged: wallpaperModel.searchText = searchText
    onFilterTypeChanged: wallpaperModel.filterType = filterType
    onOnlyFavoritesChanged: wallpaperModel.onlyFavorites = onlyFavorites

    header: ToolBar {
        padding: 10
        background: Rectangle { color: "#1b1f27" }
        RowLayout {
            anchors.fill: parent
            spacing: 10
            Label {
                text: "Linux Wallpaper Engine"
                color: "#f2f4f8"
                font.pixelSize: 18
                font.bold: true
            }
            TextField {
                id: searchField
                Layout.preferredWidth: 260
                placeholderText: "Buscar por nome ou caminho..."
                color: "#eef2f7"
                background: Rectangle { color: "#11141a"; radius: 4; border.color: "#2f3746" }
                onTextChanged: root.searchText = text.trim().toLowerCase()
            }
            ComboBox {
                id: typeFilter
                model: ["all", "scene", "video", "web", "application", "unknown"]
                onActivated: root.filterType = currentText
            }
            Button {
                text: "★"
                checkable: true
                checked: root.onlyFavorites
                onClicked: root.onlyFavorites = checked
                ToolTip.visible: hovered
                ToolTip.text: "Apenas favoritos"
            }
            Item { Layout.fillWidth: true }
            Label {
                text: wallpaperModel.resultCount + " / " + daemon.wallpaperCount + " wallpapers"
                color: "#9aa4b2"
            }
            Button {
                text: daemon.paused ? "Retomar" : "Pausar"
                onClicked: daemon.setPaused(!daemon.paused)
                ToolTip.visible: hovered
                ToolTip.text: "Pausa/retoma apenas processos gerenciados pelo app"
            }
            Button {
                text: "Recentes"
                onClicked: historyDialog.open()
            }
            Button {
                text: "Configurações"
                onClicked: settingsDialog.open()
            }
            Button {
                text: "Rescan"
                onClicked: daemon.scanLibrary()
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 72
            radius: 8
            color: "#1b1f27"
            border.color: "#2a3140"
            RowLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10
                ColumnLayout {
                    Layout.fillWidth: true
                    Label { text: "Engine backend"; color: "#9aa4b2"; font.pixelSize: 11 }
                    Label { text: daemon.engineBinary(); color: "#d7dde7"; elide: Text.ElideMiddle; Layout.fillWidth: true }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Label { text: "Config"; color: "#9aa4b2"; font.pixelSize: 11 }
                    Label { text: configPath; color: "#d7dde7"; elide: Text.ElideMiddle; Layout.fillWidth: true }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12

            Frame {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 700
                padding: 8
                background: Rectangle { color: "#1b1f27"; radius: 8; border.color: "#2a3140" }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Label { text: "Biblioteca"; color: "#d7dde7"; font.bold: true }
                        Item { Layout.fillWidth: true }
                        Label { text: "Ordenar"; color: "#9aa4b2"; font.pixelSize: 11 }
                        ComboBox {
                            model: ["title", "type", "author", "id"]
                            currentIndex: Math.max(0, model.indexOf(wallpaperModel.sortBy))
                            onActivated: wallpaperModel.sortBy = currentText
                        }
                        Label { text: "Por página"; color: "#9aa4b2"; font.pixelSize: 11 }
                        ComboBox {
                            model: [12, 24, 48, 96]
                            currentIndex: Math.max(0, model.indexOf(wallpaperModel.pageSize))
                            onActivated: wallpaperModel.pageSize = Number(currentText)
                        }
                    }

                    ListView {
                        id: list
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: wallpaperModel
                        spacing: 6
                        delegate: Rectangle {
                            width: list.width
                            height: 64
                            radius: 6
                            color: root.selectedPath === path ? "#2b3a55" : (mouse.containsMouse ? "#232834" : "transparent")
                            border.color: root.selectedPath === path ? "#5b8def" : "transparent"
                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 10
                                Rectangle {
                                    width: 84; height: 48; radius: 4; color: "#0f1115"; clip: true
                                    Image {
                                        anchors.right: parent.right; anchors.top: parent.top
                                        width: 16; height: 16
                                        source: isFavorite ? "star.png" : ""
                                        visible: isFavorite
                                    }
                                    Image {
                                        anchors.fill: parent
                                        fillMode: Image.PreserveAspectCrop
                                        source: preview ? "file://" + preview : ""
                                        asynchronous: true
                                        visible: preview !== ""
                                    }
                                    Label {
                                        anchors.centerIn: parent
                                        visible: preview === ""
                                        text: typeName
                                        color: "#6f7a8a"
                                        font.pixelSize: 10
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Label { text: title; color: "#eef2f7"; elide: Text.ElideRight; Layout.fillWidth: true; font.pixelSize: 13 }
                                    Label {
                                        text: (typeName || "unknown")
                                              + (activeOutputs ? "  •  ativo em: " + activeOutputs : "")
                                              + "  •  " + path
                                        color: activeOutputs ? "#8fb3ff" : "#8b95a5"
                                        elide: Text.ElideMiddle
                                        Layout.fillWidth: true
                                        font.pixelSize: 11
                                    }
                                }
                            }
                            MouseArea {
                                id: mouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: {
                                    root.selectedPath = path
                                    root.selectedTitle = title
                                    root.selectedPreview = preview
                                    root.selectedType = typeName
                                    daemon.loadProperties(path)
                                }
                            }
                            Button {
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 4
                                width: 28; height: 28
                                padding: 0
                                text: isFavorite ? "★" : "☆"
                                ToolTip.visible: hovered
                                ToolTip.text: isFavorite ? "Remover dos favoritos" : "Adicionar aos favoritos"
                                onClicked: daemon.toggleFavorite(path)
                                background: Rectangle { color: "#1b1f27"; radius: 4; border.color: "#3b4557" }
                            }
                        }
                        ScrollBar.vertical: ScrollBar {}
                    }

                    Label {
                        Layout.alignment: Qt.AlignHCenter
                        visible: list.count === 0
                        text: daemon.wallpaperCount === 0
                              ? "Nenhum wallpaper encontrado na Steam Workshop"
                              : "Nenhum resultado para os filtros atuais"
                        color: "#6f7a8a"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Button {
                            text: "◀"
                            enabled: wallpaperModel.page > 1
                            onClicked: wallpaperModel.previousPage()
                        }
                        Label {
                            text: "Página " + wallpaperModel.page + " / " + wallpaperModel.pageCount
                                  + "  (" + wallpaperModel.totalFiltered + " resultados)"
                            color: "#9aa4b2"
                        }
                        Button {
                            text: "▶"
                            enabled: wallpaperModel.page < wallpaperModel.pageCount
                            onClicked: wallpaperModel.nextPage()
                        }
                        Item { Layout.fillWidth: true }
                        Label { text: "Status: " + daemon.status; color: "#8b95a5"; elide: Text.ElideRight; Layout.fillWidth: true }
                    }
                }
            }

            Frame {
                Layout.preferredWidth: 340
                Layout.fillHeight: true
                padding: 14
                background: Rectangle { color: "#1b1f27"; radius: 8; border.color: "#2a3140" }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 10

                    Label { text: "Selecionado"; color: "#9aa4b2"; font.pixelSize: 11 }
                    Label {
                        text: root.selectedTitle || "Nenhum wallpaper selecionado"
                        color: "#f2f4f8"
                        wrapMode: Text.Wrap
                        font.pixelSize: 16
                        font.bold: true
                        Layout.fillWidth: true
                    }
                    Label {
                        text: root.selectedType ? ("Tipo: " + root.selectedType) : ""
                        color: "#9aa4b2"
                        visible: root.selectedType !== ""
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 180
                        radius: 6
                        color: "#0f1115"
                        clip: true
                        Image {
                            anchors.fill: parent
                            fillMode: Image.PreserveAspectFit
                            source: root.selectedPreview ? "file://" + root.selectedPreview : ""
                            asynchronous: true
                        }
                        Label {
                            anchors.centerIn: parent
                            visible: !root.selectedPreview
                            text: "Sem preview"
                            color: "#6f7a8a"
                        }
                    }

                    Label {
                        text: root.selectedPath
                        color: "#8b95a5"
                        wrapMode: Text.WrapAnywhere
                        Layout.fillWidth: true
                        font.pixelSize: 11
                    }

                    Item { Layout.fillHeight: true }

                    Label {
                        text: "Propriedades (" + daemon.properties.rowCount() + ")"
                        color: "#9aa4b2"
                        font.pixelSize: 11
                    }
                    ListView {
                        id: propList
                        Layout.fillWidth: true
                        Layout.preferredHeight: 160
                        clip: true
                        model: daemon.properties
                        delegate: Column {
                            id: propRow
                            width: propList.width
                            visible: model.visible
                            height: model.visible ? implicitHeight : 0
                            clip: true
                            spacing: 4
                            property string hex: daemon.properties.colorToHex(model.value)
                            RowLayout {
                                width: parent.width
                                enabled: model.editable
                                Label {
                                    text: label
                                    color: "#c8d1de"
                                    font.pixelSize: 11
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                                Switch {
                                    visible: typeName === "bool"
                                    checked: value === "true" || value === "1"
                                    onToggled: daemon.setProperty(key, checked ? "true" : "false")
                                }
                                SpinBox {
                                    visible: typeName === "slider"
                                    from: minValue * 100
                                    to: Math.max(maxValue * 100, from + 1)
                                    value: Number(value) * 100
                                    onValueModified: daemon.setProperty(key, String(value / 100))
                                }
                                ComboBox {
                                    visible: typeName === "combo"
                                    Layout.preferredWidth: 130
                                    model: options
                                    textRole: "label"
                                    currentIndex: {
                                        for (var i = 0; i < options.length; ++i)
                                            if (options[i].value === value) return i
                                        return 0
                                    }
                                    onActivated: daemon.setProperty(key, options[currentIndex].value)
                                }
                                Button {
                                    visible: typeName === "color"
                                    Layout.preferredWidth: 160
                                    text: propRow.hex || "Escolher cor"
                                    onClicked: {
                                        colorDialog.currentKey = key
                                        if (propRow.hex) colorDialog.selectedColor = propRow.hex
                                        colorDialog.open()
                                    }
                                    contentItem: RowLayout {
                                        implicitHeight: 24
                                        Rectangle {
                                            Layout.preferredWidth: 16
                                            Layout.preferredHeight: 16
                                            radius: 3
                                            color: propRow.hex || "transparent"
                                            border.color: "#6f7a8a"
                                        }
                                        Label {
                                            text: propRow.hex || "Escolher cor"
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }
                                }
                                TextField {
                                    visible: typeName !== "bool" && typeName !== "slider" && typeName !== "combo" && typeName !== "color"
                                    Layout.preferredWidth: 160
                                    text: value
                                    color: "#eef2f7"
                                    background: Rectangle { color: "#11141a"; radius: 4; border.color: "#2f3746" }
                                    onEditingFinished: daemon.setProperty(key, text)
                                }
                            }
                        }
                        ScrollBar.vertical: ScrollBar {}
                    }
                    ColorDialog {
                        id: colorDialog
                        property string currentKey: ""
                        title: "Cor da propriedade"
                        onAccepted: {
                            if (currentKey)
                                daemon.setProperty(currentKey, daemon.properties.hexToColor(selectedColor.toString()))
                        }
                    }

                    Label { text: "Output (vazio = janela)"; color: "#9aa4b2"; font.pixelSize: 11 }
                    ComboBox {
                        id: screenCombo
                        Layout.fillWidth: true
                        editable: true
                        model: [""]
                        currentIndex: 0
                        Component.onCompleted: {
                            var list = [""]
                            var mons = daemon.monitors
                            for (var i = 0; i < mons.length; ++i) list.push(mons[i])
                            model = list
                        }
                        Connections {
                            target: daemon
                            function onMonitorsChanged() {
                                var list = [""]
                                var mons = daemon.monitors
                                for (var i = 0; i < mons.length; ++i) list.push(mons[i])
                                screenCombo.model = list
                            }
                        }
                    }
                    Button {
                        text: "Detectar monitores"
                        Layout.fillWidth: true
                        onClicked: daemon.detectMonitors()
                    }

                    Button {
                        text: "Aplicar wallpaper"
                        enabled: root.selectedPath !== ""
                        Layout.fillWidth: true
                        onClicked: daemon.applyWallpaper(root.selectedPath, screenCombo.editText.trim())
                    }
                    Button {
                        text: "Aplicar em todos os monitores"
                        enabled: root.selectedPath !== ""
                        Layout.fillWidth: true
                        onClicked: daemon.applyToAll(root.selectedPath)
                    }
                    Button {
                        text: "Parar (output informado)"
                        Layout.fillWidth: true
                        onClicked: daemon.stopWallpaper(screenCombo.editText.trim())
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            radius: 6
            color: "#181c24"
            border.color: "#2a3140"
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                Label {
                    Layout.fillWidth: true
                    text: daemon.status
                    color: "#aeb8c7"
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
                Label {
                    text: "Ativos: " + daemon.activeCount
                    color: "#7f8b9c"
                    font.pixelSize: 11
                }
                Label {
                    visible: daemon.paused
                    text: "PAUSADO"
                    color: "#f5b942"
                    font.pixelSize: 11
                    font.bold: true
                }
            }
        }
    }

    SettingsDialog { id: settingsDialog }
    HistoryDialog {
        id: historyDialog
        onSelectWallpaper: function(path) {
            const info = wallpaperModel.detailsForPath(path)
            root.selectedPath = path
            root.selectedTitle = info.title || path
            root.selectedPreview = info.preview || ""
            root.selectedType = info.typeName || ""
            daemon.loadProperties(path)
        }
    }
}
