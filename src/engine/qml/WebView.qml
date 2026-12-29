import QtQuick
import QtWebEngine

WebEngineView {
    id: view
    property string pageUrl: ""
    anchors.fill: parent
    url: pageUrl
    backgroundColor: "black"
    settings.javascriptEnabled: true
    settings.playbackRequiresUserGesture: false
}
