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
    settings.localContentCanAccessFileUrls: false
    settings.localContentCanAccessRemoteUrls: true

    property string userPropertiesJson: "{}"

    userScripts: [
        WebEngineScript {
            name: "we-shim"
            injectionPoint: WebEngineScript.DocumentCreation
            worldId: WebEngineScript.MainWorld
            sourceCode: "
                window.wallpaperPropertyListener = window.wallpaperPropertyListener || {
                    applyUserProperties: function(props) {},
                    applyGeneralProperties: function(props) {},
                    setPaused: function(paused) {},
                    userDirectoryFilesAdded: function() {},
                    userDirectoryFilesChanged: function() {},
                    userDirectoryFilesRemoved: function() {}
                };
                window.wallpaperRegisterAudioListener = window.wallpaperRegisterAudioListener || function(cb) { window.__lweAudioCb = cb; };
                window.wallpaperRegisterMediaPropertiesListener = window.wallpaperRegisterMediaPropertiesListener || function(cb) { window.__lweMediaPropsCb = cb; };
                window.wallpaperRegisterMediaPlaybackListener = window.wallpaperRegisterMediaPlaybackListener || function(cb) { window.__lweMediaPlaybackCb = cb; };
                window.wallpaperRegisterMediaTimelineListener = window.wallpaperRegisterMediaTimelineListener || function(cb) { window.__lweMediaTimelineCb = cb; };
                window.wallpaperRegisterMediaThumbnailListener = window.wallpaperRegisterMediaThumbnailListener || function(cb) { window.__lweMediaThumbCb = cb; };
            "
        }
    ]

    function applyProperties(propsJson) {
        userPropertiesJson = propsJson || "{}";
        runJavaScript("if (window.wallpaperPropertyListener && window.wallpaperPropertyListener.applyUserProperties) { try { window.wallpaperPropertyListener.applyUserProperties(" + userPropertiesJson + "); } catch(e) { console.log(e); } }");
    }

    function setPaused(paused) {
        runJavaScript("if (window.wallpaperPropertyListener && window.wallpaperPropertyListener.setPaused) { try { window.wallpaperPropertyListener.setPaused(" + (paused ? "true" : "false") + "); } catch(e) {} }");
    }
}
