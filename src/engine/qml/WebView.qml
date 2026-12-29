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
        runJavaScript("(function(){ try {"
            + "var raw = " + userPropertiesJson + ";"
            + "var props = {};"
            + "Object.keys(raw || {}).forEach(function(k){ var v = raw[k]; props[k] = (v && typeof v === 'object' && ('value' in v)) ? v : {value: v}; });"
            + "if (window.wallpaperPropertyListener && window.wallpaperPropertyListener.applyUserProperties) window.wallpaperPropertyListener.applyUserProperties(props);"
            + "} catch(e) { console.log('lwe props', e); } })();");
    }

    function setPaused(paused) {
        runJavaScript("if (window.wallpaperPropertyListener && window.wallpaperPropertyListener.setPaused) { try { window.wallpaperPropertyListener.setPaused(" + (paused ? "true" : "false") + "); } catch(e) {} }");
    }

    function pushMpris(title, artist, album, status) {
        const t = JSON.stringify(String(title || ""));
        const a = JSON.stringify(String(artist || ""));
        const al = JSON.stringify(String(album || ""));
        const st = JSON.stringify(String(status || ""));
        runJavaScript("try {"
            + "if (window.wallpaperRegisterMediaPropertiesListener && window.__lweMediaPropsCb) { window.__lweMediaPropsCb({title:" + t + ",artist:" + a + ",albumTitle:" + al + "}); }"
            + "if (window.wallpaperRegisterMediaPlaybackListener && window.__lweMediaPlaybackCb) { window.__lweMediaPlaybackCb({state:" + st + "}); }"
            + "if (window.wallpaperMediaPropertiesListener) { window.wallpaperMediaPropertiesListener({title:" + t + ",artist:" + a + ",albumTitle:" + al + "}); }"
            + "if (window.wallpaperMediaPlaybackListener) { window.wallpaperMediaPlaybackListener({state:" + st + "}); }"
            + "} catch(e) { console.log(e); }");
    }

    function pushAudio(bands) {
        try {
            const arr = Array.isArray(bands) ? bands : []
            // WE format: 64 left + 64 right; we send mono duplicated
            const left = arr.slice(0, 64)
            while (left.length < 64) left.push(0)
            const right = left.slice()
            const payload = JSON.stringify(left.concat(right))
            runJavaScript("try { if (window.__lweAudioCb) window.__lweAudioCb(" + payload + "); if (window.wallpaperAudioListener) window.wallpaperAudioListener(" + payload + "); } catch(e) {}")
        } catch (e) {}
    }

    onLoadingChanged: function(loadRequest) {
        if (loadRequest.status === WebEngineView.LoadSucceededStatus) {
            if (userPropertiesJson && userPropertiesJson !== "{}") applyProperties(userPropertiesJson)
        }
    }
}
