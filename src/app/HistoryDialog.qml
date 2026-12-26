import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: root
    title: "Wallpapers recentes"
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 620
    height: 460
    standardButtons: Dialog.Close

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        ListView {
            id: historyList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: daemon.history
            delegate: ItemDelegate {
                width: historyList.width
                onClicked: {
                    root.close()
                    root.selectWallpaper(modelData)
                }
                contentItem: Label {
                    text: modelData
                    elide: Text.ElideMiddle
                    verticalAlignment: Text.AlignVCenter
                    color: "#eef2f7"
                    font.pixelSize: 12
                }
            }
            ScrollBar.vertical: ScrollBar {}
        }
        Label {
            visible: historyList.count === 0
            text: "Nenhum wallpaper aplicado ainda"
            color: "#9aa4b2"
            Layout.alignment: Qt.AlignHCenter | Qt.AlignVCenter
        }

        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            Button {
                text: "Limpar histórico"
                enabled: daemon.history.length > 0
                onClicked: daemon.clearHistory()
            }
        }
    }

    signal selectWallpaper(string path)
}
