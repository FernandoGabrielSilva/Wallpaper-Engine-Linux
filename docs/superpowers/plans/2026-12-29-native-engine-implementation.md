# Native Engine Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add an owned `lwe-engine` render runtime (Wayland layer-shell + window mode), tray/background/autostart/single-instance UX, real pagination, playlists, quick effects, and native `.pkg/.tex/scene` support while keeping the AzPepoze external engine as compatibility fallback.

**Architecture:** Keep the existing Qt6/C++ app/daemon (`linux-wallpaper-engine`) as orchestrator/UI and move rendering into a separate `lwe-engine` process per output/window. The daemon talks to `lwe-engine` over the existing JSON control socket (handoff-compatible payload + new commands with ack). Native rendering uses Qt Quick (`QQuickView`) + Qt Multimedia + Qt WebEngine + QtQuick.Particles and a small `lwe-layer-shell` Qt Wayland shell plugin; pure format/parsing logic lives in testable core classes (`PkgArchive`, `TexDecoder`, `SceneLoader`, `SceneScript`, `PauseRules`, `PlaylistScheduler`).

**Tech Stack:** C++20, CMake, Qt 6.5+ (Core/Gui/Qml/Quick/QuickControls2/Widgets/Network/Test/Multimedia/WebEngineCore/WebEngineQuick/WaylandClientPrivate/ShaderTools/DBus), wayland-scanner/libwayland, LZ4, FFTW3f, PulseAudio simple API.

**Spec:** `docs/superpowers/specs/2026-12-29-native-engine-and-shell-design.md`

## Global Constraints

- Do not touch the active desktop wallpaper without explicit confirmation; render/layer-shell tests run only in `--window` mode or an isolated compositor (mini compositor with `libwayland-server` or Weston headless `--use-gl`), never on the real Hyprland background.
- Do not read-modify Steam Workshop content; do not write into Workshop directories; `.pkg` materialization goes only to `~/.cache/linux-wallpaper-engine/pkg/<hash>/`.
- Do not modify `/home/nandex/Aplicativos/linux-wallpaperengine-mpris` or original Wallpaper Engine assets/binaries.
- No `Application` wallpapers (security). `WallpaperType::Application` is never launched/rendered.
- Native engine is default (`renderEngine="native"`); external AzPepoze engine remains selectable (`renderEngine="external"`).
- WebEngine render path uses public Qt6 APIs only: `QtWebEngineQuick::initialize()` before `QGuiApplication`, QML `WebEngineView` (`import QtWebEngine`), shim via `QWebEngineProfile::defaultProfile()->scripts()->insert(QWebEngineScript)`. No `QQuickWebEngineView` private header.
- Shaders are precompiled `.qsb` via `qt_add_shaders` (`PREFIX "/shaders"`), not inline GLSL strings.
- Pause/play for native engine uses control socket commands and requires ack `{"ok":true}` within timeout; `SIGSTOP`/`SIGCONT` is fallback only for owned native processes (`ownsProcess()`), never for non-owned/handoff-external processes.
- Design/UI behavior should follow the original Wallpaper Engine flow as reference (library, preview, properties, monitor target, playlists/settings) while keeping this project's own identity; use original install and AzPepoze only as read-only behavioral reference.
- Commits: Conventional Commits in English, no coauthor/trailer/AI mention, no history rewrite, no push/merge without explicit request.

## Review Focus

- `.pkg` materialization and web local server reject path traversal (`..`, absolute paths, `C:`, NUL/control chars, backslash tricks) and refuse to follow pre-existing symlinks that resolve outside the allowed root; invalid HTTP ranges return `416`/safe error (no crash, no out-of-root read). Test: `PkgArchive` traversal/symlink cases + `WebLocalServer` canonical-path and range tests.
- Pause/play command to a hung or dead native socket returns failure after timeout and never blocks the daemon/UI thread; `SIGSTOP`/`SIGCONT` fallback is used only when `WallpaperProcess::ownsProcess()` is true (external handoff process never signaled). Test: `ControlClient` timeout/ack test with fake socket + `WallpaperProcess` pause test proving non-owned process is not signaled.
- Corrupt/malicious `.tex` (`decompSize > 512MiB`, `mip_count > 64`, huge `image_count`, OOB `image_index`, `dataSize` past EOF, unknown `format_id`, `frame_count` 0 or > 1,000,000, frame rect outside image) returns a clean error (`ok==false`, message) with no crash/OOM. Test: `TexDecoder` malformed-input table-driven cases.
- `SceneScript` with infinite loop/throw/invalid `createScriptProperties` is interrupted by `QDeadlineTimer` budget, disabled after 3 consecutive runtime errors, logs once, and falls back to static value (render continues). Test: `SceneScript` bad-script cases.
- Single-instance stale lock/socket or missing system tray does not leave the app inaccessible; second instance hands off command and exits 0, primary cleans stale endpoint, and close/minimize hide only when tray is actually available. Test: `SingleInstance` stale/takeover tests + `WindowLifecycle` `shouldHideOnClose/Minimize` cases.

---
### Task 1: Config, paths, and legacy test alignment

**Files:**
- Modify: `src/core/Config.h`
- Modify: `src/core/Config.cpp`
- Modify: `src/core/Paths.h`
- Modify: `src/core/Paths.cpp`
- Modify: `src/core/WallpaperProject.h`
- Modify: `src/core/WallpaperProject.cpp`
- Modify: `src/steam/SteamLibraryScanner.cpp`
- Modify: `src/backend/ControlClient.h`
- Modify: `src/backend/ControlClient.cpp`
- Modify: `tests/CoreTests.cpp`
- Test: `tests/CoreTests.cpp`

**Interfaces:**
- Consumes: existing `AppConfig`/`MonitorConfig` snake_case JSON (`Config::toJson/fromJson`), `Paths::defaultEngineBinary/defaultWorkshopRoots`, `WallpaperType` enum.
- Produces: `AppConfig` fields `renderEngine` ("native" default, "external" allowed), `nativeEngineBinary`, `showTrayIcon=true`, `minimizeToTray=true`, `closeToTray=true`, `startWithSystem=false`, `startInBackground=true`, `restoreOnStartup=true`, `fullscreenMode=1` (1=maximized-or-fullscreen, 2=real-fullscreen), `pauseOnMaximized=false`, `fpsOnBattery=0`, `idlePauseSeconds=0`, `pauseOnLock=false`, `audioDevice`, `automuteOthers=false`, `audioSensitivity=1.0f`, `wallpaperEffects` (`QVariantMap` path->effects map), `disabledObjects` (`QVariantMap` path->string list), `playlists` (`QVariantList`), `activePlaylist`, `playlistRunning=false`, `pageSize=24`; `MonitorConfig::audioDevice`; `Paths::defaultAssetsDir()` and `Paths::findAssetsDirIn(const QStringList&)` returning Steam `wallpaper_engine/assets` when present; `WallpaperType::Image` + `wallpaperTypeFromString("image"/"gif")`; scanner skips `WallpaperType::Application`; `ControlClient::transitionNames()` and `ControlClient::transitionIndex(QString)` public/static.

- [ ] **Step 1: Write failing config/default/path/type tests**
  Add `configNativeDefaultsAndNewFields` in `tests/CoreTests.cpp` asserting defaults above and JSON roundtrip for every new field (`render_engine`, `native_engine_binary`, `show_tray_icon`, `minimize_to_tray`, `close_to_tray`, `start_with_system`, `start_in_background`, `restore_on_startup`, `fullscreen_mode`, `pause_on_maximized`, `fps_on_battery`, `idle_pause_seconds`, `pause_on_lock`, `audio_device`, `automute_others`, `audio_sensitivity`, `wallpaper_effects`, `disabled_objects`, `playlists`, `active_playlist`, `playlist_running`, `page_size`, `MonitorConfig.audio_device`). Add `pathsDefaultAssetsDir` with temp dirs. Add `wallpaperTypeImageAndFilterApplication` proving `image/gif` parse and scanner ignores a project whose `type` is `application`.

- [ ] **Step 2: Run tests to verify they fail**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests configNativeDefaultsAndNewFields`
  Expected: FAIL (missing fields/methods/type behavior).

- [ ] **Step 3: Implement minimal config/path/type changes**
  Add fields with defaults in `Config.h`; serialize/deserialize snake_case in `Config.cpp` (preserve existing key names). Add `Paths::defaultAssetsDir()`/`findAssetsDirIn()` scanning Steam roots for `steamapps/common/wallpaper_engine/assets`. Add `WallpaperType::Image`; map `image/gif` in `wallpaperTypeFromString`; include `image` in `wallpaperTypeName`. In `SteamLibraryScanner::scan()` skip projects whose type is `Application`. Move `transitionNames()/transitionIndex()` to public/static in `ControlClient`.

- [ ] **Step 4: Align legacy daemon tests with explicit engine mode**
  In the 6 legacy tests that spawn a fake external engine (`daemonBatteryPause`, `monitorOptionsOverride`, `daemonPauseAndActiveCount`, `daemonFullscreenPausesOnlyOneOutput`, `daemonStopsEngineOnDestruction`, `daemonHandoffCountsActive`), set `cfg.renderEngine = "external"; cfg.engineBinary = fakeEngine;` and keep existing assertions unchanged.

- [ ] **Step 5: Run focused tests**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests configNativeDefaultsAndNewFields && QT_QPA_PLATFORM=offscreen ./build/lwe_tests pathsDefaultAssetsDir && QT_QPA_PLATFORM=offscreen ./build/lwe_tests wallpaperTypeImageAndFilterApplication`
  Expected: PASS.

- [ ] **Step 6: Run full core suite**
  Run: `QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 7: Commit**
  Run: `git add src/core/Config.h src/core/Config.cpp src/core/Paths.h src/core/Paths.cpp src/core/WallpaperProject.h src/core/WallpaperProject.cpp src/steam/SteamLibraryScanner.cpp src/backend/ControlClient.h src/backend/ControlClient.cpp tests/CoreTests.cpp && git commit -m "feat(core): extend config schema and wallpaper type handling"`

### Task 2: Wallpaper resolver

**Files:**
- Create: `src/core/WallpaperResolver.h`
- Create: `src/core/WallpaperResolver.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CoreTests.cpp`
- Test: `tests/CoreTests.cpp`

**Interfaces:**
- Consumes: `WallpaperProject::fromProjectJson`, `WallpaperProperties`, `WallpaperType`, `QFileInfo/QDir/QJsonDocument`.
- Produces: `struct ResolvedWallpaper { QString sourcePath; QString projectDir; QString projectJson; QString mainFile; QString absoluteMainFile; WallpaperType type = WallpaperType::Unknown; bool valid = false; QString reason; };` and `class WallpaperResolver` with `static ResolvedWallpaper resolve(const QString& path); static QString projectJsonFor(const QString& path); static QMap<QString, QString> propertyDefaultsFor(const QString& path);`.

- [ ] **Step 1: Write failing resolver tests**
  Add `wallpaperResolverResolvesProjectDirFileAndPkg`: temp dir with `project.json` (`file":"scene.json","type":"scene"`) resolves dir to main file; direct `.mp4` resolves as video; direct `.pkg` resolves as scene with sibling `project.json` used for defaults; missing main file gives `valid==false`.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests wallpaperResolverResolvesProjectDirFileAndPkg`
  Expected: FAIL (missing symbols).

- [ ] **Step 3: Implement resolver**
  Implement `resolve()`: if path is dir, read `project.json`; if file is `.json` project, use its dir; if file is media/pkg/html, use file as main and associate sibling `project.json`. `propertyDefaultsFor()` loads `WallpaperProperties` from `projectJsonFor(path)` and returns defaults map.

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests wallpaperResolverResolvesProjectDirFileAndPkg && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/core/WallpaperResolver.h src/core/WallpaperResolver.cpp CMakeLists.txt tests/CoreTests.cpp && git commit -m "feat(core): add wallpaper path resolver"`

### Task 3: Pause rules

**Files:**
- Create: `src/daemon/PauseRules.h`
- Create: `src/daemon/PauseRules.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CoreTests.cpp`
- Test: `tests/CoreTests.cpp`

**Interfaces:**
- Produces: `struct HyprClientInfo { QString windowClass; QString initialClass; bool mapped=false; bool hidden=false; int monitorId=-1; QString workspaceType; int fullscreen=0; int fullscreenClient=0; };` `class PauseRules` with `static QVector<HyprClientInfo> parseHyprClients(const QByteArray& json); static bool clientTriggersPause(const HyprClientInfo& c, int fullscreenMode, bool pauseOnMaximized, const QStringList& classFilter); static QSet<QString> fullscreenPausedOutputs(const QVector<HyprClientInfo>& clients, const QMap<int,QString>& monitorNamesById, int fullscreenMode, bool pauseOnMaximized, const QStringList& classFilter); static QSet<QString> maximizedPausedOutputs(...); static int effectiveFps(int configuredFps, bool onBattery, int fpsOnBattery); static bool shouldAutomuteOthers(const QVector<QVariantMap>& sinkInputs, quint64 ownPid, bool automuteEnabled);`.

- [ ] **Step 1: Write failing pause rule tests**
  Add tests covering: fullscreenMode `2` pauses only real fullscreen (`fullscreen==2` or `fullscreenClient==2`), fullscreenMode `1` pauses fullscreen or maximized (`fullscreen>=1`), `pauseOnMaximized` independent, class filter empty=any and non-empty=matching only, monitor id mapping, `effectiveFps` uses `fpsOnBattery` only when on battery and value >0, automute returns false when disabled/no other streams and true when another non-corked sink-input exists.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests pauseRulesFullscreenModes`
  Expected: FAIL.

- [ ] **Step 3: Implement `PauseRules`**
  Pure functions only (no DBus/process calls). Parse Hyprland JSON defensively (ignore malformed entries).

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests pauseRulesFullscreenModes && QT_QPA_PLATFORM=offscreen ./build/lwe_tests pauseRulesAutomute && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/daemon/PauseRules.h src/daemon/PauseRules.cpp CMakeLists.txt tests/CoreTests.cpp && git commit -m "feat(daemon): add pure pause and automute rules"`

### Task 4: Playlist scheduler

**Files:**
- Create: `src/core/PlaylistScheduler.h`
- Create: `src/core/PlaylistScheduler.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CoreTests.cpp`
- Test: `tests/CoreTests.cpp`

**Interfaces:**
- Produces: `struct SchedulePoint { QTime time; QString wallpaper; }; struct PlaylistEntry { QString name; QStringList items; int intervalMinutes = 30; bool shuffle = false; QString mode = "interval"; QVector<SchedulePoint> schedule; QString transition = "random"; static PlaylistEntry fromVariant(const QVariantMap&); QVariantMap toVariant() const; bool isValid() const; };` `class PlaylistScheduler` with `static QString nextInInterval(const PlaylistEntry&, const QString& current, bool* wrapped=nullptr); static QString currentAt(const PlaylistEntry&, const QTime& now); static QPair<QTime, QString> nextAfter(const PlaylistEntry&, const QTime& now);`.

- [ ] **Step 1: Write failing playlist tests**
  Cases: interval sequential next wraps; shuffle never repeats immediate current when >1 item; schedule picks last `<= now` and wraps past midnight; invalid/empty playlist returns empty string.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests playlistSchedulerIntervalAndSchedule`
  Expected: FAIL.

- [ ] **Step 3: Implement scheduler**
  Pure, deterministic with injectable "now" (`QTime`) and no timers.

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests playlistSchedulerIntervalAndSchedule && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/core/PlaylistScheduler.h src/core/PlaylistScheduler.cpp CMakeLists.txt tests/CoreTests.cpp && git commit -m "feat(core): add playlist scheduler"`

### Task 5: Autostart manager

**Files:**
- Create: `src/core/AutostartManager.h`
- Create: `src/core/AutostartManager.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CoreTests.cpp`
- Test: `tests/CoreTests.cpp`

**Interfaces:**
- Produces: `class AutostartManager` with `static QString autostartDir(); static QString desktopFilePath(); static bool isEnabled(); static bool setEnabled(bool enabled, bool startInBackground, const QString& executablePath); static QString buildDesktopContent(bool startInBackground, const QString& executablePath);`.

- [ ] **Step 1: Write failing autostart tests**
  Use temp `LWE_AUTOSTART_DIR`. Assert content contains `Type=Application`, `Exec="<path>" --autostart --hidden` when background true (quote path with space), and no `--hidden` when false; `setEnabled(false)` removes file.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests autostartManagerWritesDesktopFile`
  Expected: FAIL.

- [ ] **Step 3: Implement manager**
  Use `QSaveFile` for atomic write; create dir; honor `LWE_AUTOSTART_DIR` override.

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests autostartManagerWritesDesktopFile && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/core/AutostartManager.h src/core/AutostartManager.cpp CMakeLists.txt tests/CoreTests.cpp && git commit -m "feat(core): add XDG autostart manager"`

### Task 6: Single instance

**Files:**
- Create: `src/app/SingleInstance.h`
- Create: `src/app/SingleInstance.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CoreTests.cpp`
- Test: `tests/CoreTests.cpp`

**Interfaces:**
- Produces: `class SingleInstance : public QObject` (`Q_OBJECT`) with `explicit SingleInstance(QObject* parent=nullptr); bool tryAcquire(); bool isPrimary() const; static bool sendToPrimary(const QJsonObject& message, int timeoutMs=2000); void setMessageHandler(std::function<QJsonObject(const QJsonObject&)> handler);` signal `messageReceived(QJsonObject)`.

- [ ] **Step 1: Write failing single-instance tests**
  Use temp `XDG_RUNTIME_DIR`. First instance acquires; second `sendToPrimary({"cmd":"show"})` returns true and primary handler receives it; stale socket file is cleaned up.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests singleInstanceHandsOffMessage`
  Expected: FAIL.

- [ ] **Step 3: Implement single instance**
  `QLockFile` + `QLocalServer` under `Paths::runtimeDir()` (`app.lock`, `app.sock`); JSON line protocol; remove stale socket before listen when lock is free.

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests singleInstanceHandsOffMessage && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/app/SingleInstance.h src/app/SingleInstance.cpp CMakeLists.txt tests/CoreTests.cpp && git commit -m "feat(app): add single-instance handoff"`

### Task 7: WallpaperModel pagination/sort/active outputs

**Files:**
- Modify: `src/app/WallpaperModel.h`
- Modify: `src/app/WallpaperModel.cpp`
- Modify: `tests/CoreTests.cpp`
- Test: `tests/CoreTests.cpp`

**Interfaces:**
- Consumes: existing roles and filter API.
- Produces: properties/invokables `page`, `pageSize`, `pageCount`, `totalFiltered`, `sortBy`, `sortAscending`, `tagFilter`; `ActiveOutputsRole` (`activeOutputs` string); `Q_INVOKABLE void setPage(int)`/`setPageSize(int)`/`setSortBy(QString)`/`setSortAscending(bool)`/`setTagFilter(QString)`/`setActiveWallpapers(const QMap<QString,QString>& outputToPath)`.

- [ ] **Step 1: Write failing pagination/sort tests**
  Add `wallpaperModelPaginationSortAndActiveOutputs`: 30 items, `pageSize=12` => `pageCount=3`; page 2 returns items 13-24 by selected sort; filter/search resets to page 1; `activeOutputs` role reflects mapped output name.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests wallpaperModelPaginationSortAndActiveOutputs`
  Expected: FAIL.

- [ ] **Step 3: Implement model pipeline**
  Build `m_filtered` indices then slice `m_visible` by page; clamp page on data/filter changes; sort with `QCollator` for stable title/author/type/id.

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests wallpaperModelPaginationSortAndActiveOutputs && QT_QPA_PLATFORM=offscreen ./build/lwe_tests wallpaperModelFilters && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/app/WallpaperModel.h src/app/WallpaperModel.cpp tests/CoreTests.cpp && git commit -m "feat(app): add wallpaper pagination and sorting"`

### Task 8: Daemon settings/properties/playlists/active map

**Files:**
- Modify: `src/daemon/WallpaperDaemon.h`
- Modify: `src/daemon/WallpaperDaemon.cpp`
- Modify: `tests/CoreTests.cpp`
- Test: `tests/CoreTests.cpp`

**Interfaces:**
- Consumes: `WallpaperResolver`, `PlaylistScheduler`, `AutostartManager`, `AppConfig` new fields.
- Produces: `QVariantMap activeWallpapers() const` (output/window->path), signal `activeWallpapersChanged()`; `settings()`/`updateSettings()` include new fields; `loadProperties()` resolves by `WallpaperResolver::projectJsonFor`; `makeLaunchOptions()` uses `WallpaperResolver::propertyDefaultsFor(wallpaperPath)` merged with `m_config.wallpaperProperties.value(wallpaperPath)` (never `currentProperties()` from another wallpaper); playlist invokables `startPlaylist(QString name, QString output=QString())`, `stopPlaylist()`, `nextPlaylistItem()`, `playlists()`, `setPlaylists(QVariantList)`.

- [ ] **Step 1: Write failing daemon tests**
  Add `daemonMakeLaunchOptionsUsesWallpaperDefaults` (load properties for A, apply B => options contain B defaults, not A values). Add `daemonSettingsRoundTripNewFields` for new settings keys. Add `daemonActiveWallpapersMap`.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests daemonMakeLaunchOptionsUsesWallpaperDefaults`
  Expected: FAIL.

- [ ] **Step 3: Implement daemon changes**
  Use `WallpaperResolver` for defaults; emit `activeWallpapersChanged()` in `notifyActiveCount()`; wire `AutostartManager::setEnabled` when `startWithSystem/startInBackground` changes (best-effort, log warning on failure). Playlist timers use `QTimer`; `output==""` means test window, `"all"` means all known outputs/current slots.

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests daemonMakeLaunchOptionsUsesWallpaperDefaults && QT_QPA_PLATFORM=offscreen ./build/lwe_tests daemonSettingsRoundTripNewFields && QT_QPA_PLATFORM=offscreen ./build/lwe_tests daemonActiveWallpapersMap && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/daemon/WallpaperDaemon.h src/daemon/WallpaperDaemon.cpp tests/CoreTests.cpp && git commit -m "feat(daemon): add resolver-based properties and playlist controls"`

### Task 9: Daemon power/idle/lock/automute policies

**Files:**
- Modify: `src/daemon/WallpaperDaemon.h`
- Modify: `src/daemon/WallpaperDaemon.cpp`
- Modify: `tests/CoreTests.cpp`
- Test: `tests/CoreTests.cpp`

**Interfaces:**
- Consumes: `PauseRules`, `PowerSupply`, `Qt6::DBus`.
- Produces: daemon applies `fullscreenMode`, `pauseOnMaximized`, `idlePauseSeconds` (logind IdleHint), `pauseOnLock` (logind LockedHint), `fpsOnBattery` live via control socket `{"cmd":"fps","fps":N}` without restart, `automuteOthers` via control socket volume/mute command without mutating `m_config.muted`.

- [ ] **Step 1: Write failing policy tests**
  Add `daemonIdleAndLockPause` using injected logind state seams (`setLogindHintsForTests` or equivalent test seam). Add `daemonBatteryFpsUpdatesWithoutRestart` using fake engine socket capturing messages and asserting PID unchanged and `fps` command received. Add `daemonAutomuteDoesNotChangeUserMuted`.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests daemonBatteryFpsUpdatesWithoutRestart`
  Expected: FAIL.

- [ ] **Step 3: Implement policy refresh**
  Poll/pull hints on a small timer only when relevant features enabled. Keep `m_paused` (manual) separate from policy pauses. For automute, compute desired volume/mute from sink-input list and send transient command; restore on un-automute.

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests daemonIdleAndLockPause && QT_QPA_PLATFORM=offscreen ./build/lwe_tests daemonBatteryFpsUpdatesWithoutRestart && QT_QPA_PLATFORM=offscreen ./build/lwe_tests daemonAutomuteDoesNotChangeUserMuted && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/daemon/WallpaperDaemon.h src/daemon/WallpaperDaemon.cpp tests/CoreTests.cpp && git commit -m "feat(daemon): add idle lock battery fps and automute policies"`

### Task 10: Backend/control native command support

**Files:**
- Modify: `src/backend/EngineBackend.h`
- Modify: `src/backend/EngineBackend.cpp`
- Modify: `src/backend/ControlClient.h`
- Modify: `src/backend/ControlClient.cpp`
- Modify: `src/backend/WallpaperProcess.h`
- Modify: `src/backend/WallpaperProcess.cpp`
- Modify: `tests/CoreTests.cpp`
- Test: `tests/CoreTests.cpp`

**Interfaces:**
- Produces: `EngineBackend::Mode`/field for `renderEngine`; `QString binaryFor(const AppConfig&)`; native args: positional `<path>` (or `--path` kept consistent) plus `--screen-root --layer --width --height --window --fps --volume --silent --scaling --transition --transition-duration --transition-mode --set-property k=v` (repeatable), `--disable-object <name>` (repeatable), `--effects <json>`, `--audio-sensitivity <f>`, `--audio-device <s>`; external args unchanged byte-for-byte when `renderEngine=="external"`. `ControlClient::sendCommand(const QString& key, const QJsonObject& cmd, QJsonObject* reply=nullptr, int timeoutMs=1500)` requiring `ok:true`. `WallpaperProcess::pauseNative()/playNative()` uses socket command for native owned process and falls back to SIGSTOP/SIGCONT only when `ownsProcess()` and command fails.

- [ ] **Step 1: Write failing backend/control tests**
  Add `engineBackendBuildsNativeArgs` (exact flags). Add `engineBackendExternalArgsUnchanged`. Add `controlClientSendCommandRequiresAckAndTimeout`. Add `wallpaperProcessPauseUsesSocketForNativeOwned`.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests engineBackendBuildsNativeArgs`
  Expected: FAIL.

- [ ] **Step 3: Implement backend/control changes**
  Keep external path untouched; add native path builder. `sendCommand` reads one JSON line response and enforces timeout. `WallpaperProcess` stores last control key/mode.

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests engineBackendBuildsNativeArgs && QT_QPA_PLATFORM=offscreen ./build/lwe_tests controlClientSendCommandRequiresAckAndTimeout && QT_QPA_PLATFORM=offscreen ./build/lwe_tests wallpaperProcessPauseUsesSocketForNativeOwned && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/backend/EngineBackend.h src/backend/EngineBackend.cpp src/backend/ControlClient.h src/backend/ControlClient.cpp src/backend/WallpaperProcess.h src/backend/WallpaperProcess.cpp tests/CoreTests.cpp && git commit -m "feat(backend): add native engine command protocol"`

### Task 11: Wayland layer-shell plugin

**Files:**
- Create: `src/engine/layershell/layershell.h`
- Create: `src/engine/layershell/layershell.cpp`
- Create: `src/engine/layershell/plugin.cpp`
- Create: `src/engine/layershell/plugin.json`
- Create: `tests/layershell/LayerShellClient.cpp`
- Create: `tests/layershell/LayerShellTests.cpp`
- Modify: `CMakeLists.txt`
- Test: `tests/layershell/LayerShellTests.cpp`

**Interfaces:**
- Produces: Qt Wayland shell plugin `lwe-layer-shell` (`wayland-shell-integration/liblwe-layer-shell.so`) using `QtWaylandClientPrivate` + generated protocol from `protocols/wlr-layer-shell-unstable-v1.xml`; supports window properties `lweLayer` (`background|bottom|top|overlay`), `lweScope`, `lweExclusiveZone`, `lweKeyboard`, `lweMouseInput`.

- [ ] **Step 1: Add failing layer-shell integration test harness**
  Create mini compositor test (`QTEST_GUILESS_MAIN`) that binds only needed globals (`wl_compositor`, `wl_shm`, `wl_output`, `zwlr_layer_shell_v1`) and launches `lwe_layershell_client` subprocess with `QT_QPA_PLATFORM=wayland` and `QT_PLUGIN_PATH=<build>/plugins`.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_layershell_tests lwe_layershell_client && QT_QPA_PLATFORM=offscreen ctest --test-dir build -R layer_shell --output-on-failure`
  Expected: FAIL (plugin/client missing or assertions not met).

- [ ] **Step 3: Implement plugin using validated prototype shape**
  Follow prototype in `/tmp/opencode/lsprobe`: integration template v4, create layer surface only (no xdg surface), set anchor 15, size/keyboard/exclusive zone/input region, ack configure, apply configure, close on `closed`.

- [ ] **Step 4: Run layer-shell test in isolated runtime dir**
  Run: `cmake --build build -j$(nproc) --target lwe_layershell_tests lwe_layershell_client && QT_QPA_PLATFORM=offscreen ctest --test-dir build -R layer_shell --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add CMakeLists.txt src/engine/layershell tests/layershell protocols/wlr-layer-shell-unstable-v1.xml && git commit -m "feat(engine): add native Wayland layer-shell plugin"`

### Task 12: App tray/single-instance/autostart/doctor

**Files:**
- Create: `src/app/TrayController.h`
- Create: `src/app/TrayController.cpp`
- Modify: `src/app/main.cpp`
- Modify: `src/app/WindowLifecycle.h/.cpp` (create if missing)
- Modify: `tests/CoreTests.cpp`
- Modify: `CMakeLists.txt`
- Test: `tests/CoreTests.cpp`

**Interfaces:**
- Produces: `WindowLifecycle` pure decisions `shouldHideOnClose(bool closeToTray, bool trayAvailable)`, `shouldHideOnMinimize(...)`; `TrayController` owning `QSystemTrayIcon/QMenu`; `main.cpp` uses `QApplication`, handles `--hidden/--show/--autostart`, single-instance handoff, autostart apply via settings, model pageSize from config, active outputs bridge, `--doctor` checks native/external engine + plugin when native.

- [ ] **Step 1: Write failing lifecycle/doctor tests**
  Add `windowLifecycleTrayRules`. Add `doctorNativeReportsMissingPlugin` via `QProcess` with isolated `LWE_CONFIG_FILE/XDG_RUNTIME_DIR`.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests windowLifecycleTrayRules`
  Expected: FAIL.

- [ ] **Step 3: Implement tray/autostart/single-instance wiring**
  Keep headless/CLI behavior. No tray hide when tray unavailable. Do not force `QT_WAYLAND_SHELL_INTEGRATION` globally in GUI process.

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_tests windowLifecycleTrayRules && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/app/main.cpp src/app/TrayController.h src/app/TrayController.cpp src/app/WindowLifecycle.h src/app/WindowLifecycle.cpp tests/CoreTests.cpp CMakeLists.txt && git commit -m "feat(app): add tray single instance and autostart"`

### Task 13: UI redesign and pagination

**Files:**
- Modify: `src/app/Main.qml`
- Modify: `src/app/SettingsDialog.qml`
- Modify: `src/app/HistoryDialog.qml`
- Create: `src/app/PlaylistsDialog.qml`
- Modify: `CMakeLists.txt` (`qt_add_qml_module` QML_FILES)
- Create: `tests/smoke-gui.sh`
- Test: `tests/smoke-gui.sh`

**Interfaces:**
- Consumes: `WallpaperModel` pagination/sort/activeOutputs roles; daemon settings/playlist/activeWallpapers APIs.
- Produces: modern dark UI with sidebar/topbar/grid-list/pagination/detail panel; settings sections (System/Tray, Pause/Power, Audio, Engine/Render, Transitions/Screen); playlists dialog; design follows original Wallpaper Engine flow (library/preview/properties/monitor selection) with own visual identity.

- [ ] **Step 1: Write failing GUI smoke script**
  Create `tests/smoke-gui.sh` running `timeout 4 env QT_QPA_PLATFORM=offscreen LWE_CONFIG_FILE=/tmp/opencode/lwe-smoke-config.json XDG_RUNTIME_DIR=/tmp/opencode/xdg ./build/linux-wallpaper-engine`; treat exit `124` as pass.

- [ ] **Step 2: Run smoke to establish baseline**
  Run: `bash tests/smoke-gui.sh`
  Expected: PASS (or FAIL with actionable error to fix).

- [ ] **Step 3: Implement QML redesign**
  Before editing, load `ui-styling` then `ui-ux-pro-max` then `ui-visual-composition`. Keep property names bound to existing QML API (`daemon.*`, `wallpaperModel.*`); remove `application` type option.

- [ ] **Step 4: Run smoke and tests**
  Run: `cmake --build build -j$(nproc) && bash tests/smoke-gui.sh && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/app/Main.qml src/app/SettingsDialog.qml src/app/HistoryDialog.qml src/app/PlaylistsDialog.qml CMakeLists.txt tests/smoke-gui.sh && git commit -m "feat(ui): redesign library with pagination and playlists"`

### Task 14: Engine core build target and pkg archive

**Files:**
- Modify: `CMakeLists.txt`
- Create: `src/engine/pkg/PkgArchive.h`
- Create: `src/engine/pkg/PkgArchive.cpp`
- Create: `tests/engine/PkgArchiveTests.cpp`
- Test: `tests/engine/PkgArchiveTests.cpp`

**Interfaces:**
- Produces: static `lwe_engine_core` target; `class PkgArchive` (`bool open(QString path, QString* error)`, `QStringList entries() const`, `bool contains(QString name) const`, `QByteArray read(QString name, QString* error=nullptr) const`, `bool materialize(const QString& cacheRoot, QString* outDir, QString* error=nullptr) const`).

- [ ] **Step 1: Write failing pkg tests**
  Cases: synthetic PKGV offset 0 and 4; reads file bytes; rejects `../evil`, absolute, drive-letter, backslash-normalized traversal; case-insensitive lookup; materialize refuses pre-existing symlink escape; real `scene.pkg` read-only case skipped if absent.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_engine_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_engine_tests`
  Expected: FAIL.

- [ ] **Step 3: Implement PkgArchive**
  Bounds-check every read; no writes to source dir; materialize to cache hash path only.

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_engine_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_engine_tests && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add CMakeLists.txt src/engine/pkg tests/engine/PkgArchiveTests.cpp && git commit -m "feat(engine): add pkg archive reader"`

### Task 15: Tex decoder

**Files:**
- Create: `src/engine/tex/TexDecoder.h`
- Create: `src/engine/tex/TexDecoder.cpp`
- Create: `src/engine/tex/TexImageProvider.h`
- Create: `src/engine/tex/TexImageProvider.cpp`
- Create: `tests/engine/TexDecoderTests.cpp`
- Modify: `CMakeLists.txt`
- Test: `tests/engine/TexDecoderTests.cpp`

**Interfaces:**
- Produces: `TexDecodeResult { bool ok=false; bool isVideo=false; QImage image; QByteArray videoBytes; QVector<TexSpriteFrame> frames; QString error; int width=0; int height=0; double totalDuration=0; };` `TexDecoder::decode(const QByteArray& bytes, int imageIndex=0)`; `TexDecoder::decodeFile(const QString& path, int imageIndex=0)`.

- [ ] **Step 1: Write failing tex tests**
  Synthetic fixtures for RGBA8/RG8/R8, BC1/BC2/BC3, LZ4 payload, TEXB0001/0003/0004 headers, mip unpad, PNG-embedded payload, MP4 `ftyp` detection, TEXS0002 frame rect/time, malformed bounds/oversize/unknown format.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_engine_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_engine_tests`
  Expected: FAIL.

- [ ] **Step 3: Implement decoder**
  Strict bounds checks and size caps (`decompSize <= 512*1024*1024`, `mip_count <= 64`); return errors, never abort.

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_engine_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_engine_tests && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/engine/tex tests/engine/TexDecoderTests.cpp CMakeLists.txt && git commit -m "feat(engine): add tex decoder"`

### Task 16: Scene loader and script engine

**Files:**
- Create: `src/engine/scene/SceneLoader.h`
- Create: `src/engine/scene/SceneLoader.cpp`
- Create: `src/engine/scene/SceneScript.h`
- Create: `src/engine/scene/SceneScript.cpp`
- Create: `tests/engine/SceneLoaderTests.cpp`
- Create: `tests/engine/SceneScriptTests.cpp`
- Modify: `CMakeLists.txt`
- Test: `tests/engine/SceneLoaderTests.cpp`

**Interfaces:**
- Produces: `SceneDocument`/`SceneLayer` structs; `SceneLoader::load(sceneJsonBytes, projectProperties)`; pure `mapOriginToItem(...)` and keyframe samplers; `SceneScript` (`load`, `update`, `applyUserProperties`, `isDisabled`, `lastError`).

- [ ] **Step 1: Write failing scene/script tests**
  Cases: origin Y-up mapping, animation keyframe sampling, `user` binding resolution, script `createScriptProperties`+`update(value)` returns changed value, bad script disables after 3 errors.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_engine_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_engine_tests`
  Expected: FAIL.

- [ ] **Step 3: Implement loader/script**
  Use QJSEngine with interrupt/deadline guard; log once per disabled script; never throw into render loop.

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_engine_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_engine_tests && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/engine/scene tests/engine/SceneLoaderTests.cpp tests/engine/SceneScriptTests.cpp CMakeLists.txt && git commit -m "feat(engine): add scene loader and script runtime"`

### Task 17: Web local server

**Files:**
- Create: `src/engine/web/WebLocalServer.h`
- Create: `src/engine/web/WebLocalServer.cpp`
- Create: `tests/engine/WebLocalServerTests.cpp`
- Modify: `CMakeLists.txt`
- Test: `tests/engine/WebLocalServerTests.cpp`

**Interfaces:**
- Produces: `WebLocalServer` (`bool start(const QString& rootDir)`, `QUrl baseUrl() const`, `void stop()`) serving only canonicalized files under root with MIME, Range (`206`/`416`), CORS headers.

- [ ] **Step 1: Write failing server tests**
  Cases: serves file under root, rejects `../`, rejects symlink escape, returns `206` for valid range and `416` for invalid range.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_engine_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_engine_tests`
  Expected: FAIL.

- [ ] **Step 3: Implement server**
  `QTcpServer` on `127.0.0.1:0`; canonical path containment check before every read.

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_engine_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_engine_tests && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/engine/web tests/engine/WebLocalServerTests.cpp CMakeLists.txt && git commit -m "feat(engine): add sandboxed local web server"`

### Task 18: Shaders (.qsb)

**Files:**
- Create: `src/engine/shaders/transitions.frag`
- Create: `src/engine/shaders/effects.frag`
- Modify: `CMakeLists.txt`
- Test: build/ctest

**Interfaces:**
- Produces: `qrc:/shaders/transitions.frag.qsb` and `qrc:/shaders/effects.frag.qsb` compiled by `qt_add_shaders`.

- [ ] **Step 1: Add failing shader resource/build expectation**
  Add a small test or build check that loads `:/shaders/transitions.frag.qsb` exists.

- [ ] **Step 2: Run build to verify missing resources fail**
  Run: `cmake --build build -j$(nproc) --target lwe_engine_tests`
  Expected: FAIL until shaders/resources are wired.

- [ ] **Step 3: Implement shaders and CMake wiring**
  Use fixed std140 layout (`qt_Matrix`, `qt_Opacity`, `params0..`) and samplers (`source`, `tex2`); transition index matches `ControlClient::transitionNames()`.

- [ ] **Step 4: Run build/tests**
  Run: `cmake --build build -j$(nproc) && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/engine/shaders CMakeLists.txt tests/engine && git commit -m "feat(engine): add precompiled transition and effect shaders"`

### Task 19: Audio spectrum and MPRIS monitor

**Files:**
- Create: `src/engine/audio/AudioSpectrum.h`
- Create: `src/engine/audio/AudioSpectrum.cpp`
- Create: `src/engine/audio/MprisMonitor.h`
- Create: `src/engine/audio/MprisMonitor.cpp`
- Create: `tests/engine/AudioMprisTests.cpp`
- Modify: `CMakeLists.txt`
- Test: `tests/engine/AudioMprisTests.cpp`

**Interfaces:**
- Produces: `AudioSpectrum` (start/stop/setSensitivity/bands signal, PulseAudio+FFTW; no crash when PulseAudio unavailable) and `MprisMonitor` (DBus MPRIS metadata/playback; pure parsing helpers testable without DBus).

- [ ] **Step 1: Write failing parsing/behavior tests**
  Test pure MPRIS metadata parsing and sensitivity normalization helpers; audio start/stop no-crash when server unavailable.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_engine_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_engine_tests`
  Expected: FAIL.

- [ ] **Step 3: Implement audio/MPRIS**
  Keep PulseAudio/FFTW in dedicated thread; expose Qt signals; tolerate missing services.

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_engine_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_engine_tests && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/engine/audio tests/engine/AudioMprisTests.cpp CMakeLists.txt && git commit -m "feat(engine): add audio spectrum and MPRIS monitor"`

### Task 20: lwe-engine binary and control server

**Files:**
- Create: `src/engine/main.cpp`
- Create: `src/engine/EngineWindow.h`
- Create: `src/engine/EngineWindow.cpp`
- Create: `src/engine/EngineControlServer.h`
- Create: `src/engine/EngineControlServer.cpp`
- Create: `tests/engine/EngineControlServerTests.cpp`
- Modify: `CMakeLists.txt`
- Test: `tests/engine/EngineControlServerTests.cpp`

**Interfaces:**
- Produces: `lwe-engine` executable with CLI flags from Task 10; local socket server accepting JSON line commands and replying `{"ok":true}`/`{"ok":false,"error":...}`; supports `ping/pause/play/fps/volume/scaling/property/effects/objects/audio/switch/screenshot`.

- [ ] **Step 1: Write failing control-server tests**
  Cases: ping returns ok; pause/play return ok; malformed JSON returns ok=false; command buffer handles partial lines.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_engine_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_engine_tests`
  Expected: FAIL.

- [ ] **Step 3: Implement control server and engine skeleton**
  Non-blocking command handling; no UI-thread deadlock on pause/play. Window mode uses normal window; Wayland non-window sets layer-shell env/plugin path before QGuiApplication.

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_engine lwe_engine_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_engine_tests && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/engine/main.cpp src/engine/EngineWindow.h src/engine/EngineWindow.cpp src/engine/EngineControlServer.h src/engine/EngineControlServer.cpp tests/engine/EngineControlServerTests.cpp CMakeLists.txt && git commit -m "feat(engine): add lwe-engine process and control server"`

### Task 21: Scene/web/video rendering runtime

**Files:**
- Modify: `src/engine/EngineWindow.*`
- Create: `src/engine/qml/WallpaperRoot.qml`
- Create: `src/engine/qml/SceneLayerItem.qml`
- Modify: `CMakeLists.txt`
- Create: `tests/engine/EngineRenderLogicTests.cpp`
- Test: `tests/engine/EngineRenderLogicTests.cpp`

**Interfaces:**
- Consumes: `PkgArchive`, `TexDecoder`, `SceneLoader`, `SceneScript`, `WebLocalServer`, `AudioSpectrum`, `MprisMonitor`.
- Produces: runtime rendering for image/video/web/scene subset; `pause/play` freezes media/animations/scripts and toggles WebEngine lifecycle state; quick effects and transition properties wired to shader uniforms.

- [ ] **Step 1: Write failing logic tests**
  Test switch/load decisions, pause state propagation, disabled-object filtering, and effect payload parsing in offscreen-safe tests.

- [ ] **Step 2: Run test to verify it fails**
  Run: `cmake --build build -j$(nproc) --target lwe_engine_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_engine_tests`
  Expected: FAIL.

- [ ] **Step 3: Implement runtime**
  Use QML `WebEngineView` and `MediaPlayer`; load textures through `image://lwetex/`; apply transitions/effects via `.qsb` materials.

- [ ] **Step 4: Run tests**
  Run: `cmake --build build -j$(nproc) --target lwe_engine lwe_engine_tests && QT_QPA_PLATFORM=offscreen ./build/lwe_engine_tests && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add src/engine/EngineWindow.h src/engine/EngineWindow.cpp src/engine/qml CMakeLists.txt tests/engine/EngineRenderLogicTests.cpp && git commit -m "feat(engine): render image video web and scene subsets"`

### Task 22: Isolated render smoke and handoff integration

**Files:**
- Create: `tests/run-render-smoke.sh`
- Create: `tests/engine/RenderSmokeTests.cpp` (optional, only if stable in Weston headless)
- Modify: `tests/CoreTests.cpp`
- Modify: `CMakeLists.txt`
- Test: `tests/run-render-smoke.sh`

**Interfaces:**
- Consumes: built `lwe-engine`, `weston` headless, `ffmpeg`.
- Produces: reproducible isolated render smoke for window mode/media/web/image paths; no desktop wallpaper changes.

- [ ] **Step 1: Write failing smoke script**
  Script creates temp XDG runtime dir, generates tiny mp4/png fixtures, runs `lwe-engine --window` under isolated Weston/offscreen as appropriate, captures screenshot/control ping.

- [ ] **Step 2: Run script to verify it fails**
  Run: `bash tests/run-render-smoke.sh`
  Expected: FAIL before runtime is complete.

- [ ] **Step 3: Make smoke pass**
  Fix only runtime issues surfaced by the script; keep test isolated.

- [ ] **Step 4: Run smoke and ctest**
  Run: `bash tests/run-render-smoke.sh && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add tests/run-render-smoke.sh tests/engine/RenderSmokeTests.cpp tests/CoreTests.cpp CMakeLists.txt && git commit -m "test(engine): add isolated render smoke coverage"`

### Task 23: Install/packaging updates

**Files:**
- Modify: `CMakeLists.txt`
- Modify: `install/install.sh`
- Modify: `install/linux-wallpaper-engine.service`
- Modify: `install/linux-wallpaper-engine.desktop`
- Modify: `install/PKGBUILD`
- Create: `tests/install-smoke.sh`
- Test: `tests/install-smoke.sh`

**Interfaces:**
- Produces: install includes `linux-wallpaper-engine`, `lwe-engine`, and layer-shell plugin; service uses `--autostart --hidden`; install script supports staging and uninstall for new binaries.

- [ ] **Step 1: Write failing install smoke script**
  Script installs to temp destdir/prefix and asserts binaries/plugin/service/desktop exist.

- [ ] **Step 2: Run script to verify it fails**
  Run: `bash tests/install-smoke.sh`
  Expected: FAIL.

- [ ] **Step 3: Implement install updates**
  Keep existing user/prefix/destdir modes; do not enable systemd service unless requested.

- [ ] **Step 4: Run install smoke and tests**
  Run: `bash tests/install-smoke.sh && QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 5: Commit**
  Run: `git add CMakeLists.txt install tests/install-smoke.sh && git commit -m "build: package native engine runtime"`

### Task 24: Docs, compatibility matrix, and final verification

**Files:**
- Modify: `README.md`
- Modify: `docs/architecture.md`
- Modify: `docs/roadmap.md`
- Modify: `docs/testing.md`
- Modify: `COMPATIBILITY.md`
- Modify: `CHANGELOG.md`
- Test: build/test commands

**Interfaces:**
- Produces: accurate docs for native/external engines, tray/autostart/single-instance, playlists, quick effects, limits (scene 3D/puppets/HLSL/automute scope), and test commands.

- [ ] **Step 1: Update docs with implemented behavior only**
  Mark features done/partial based on passing tests and real validation; keep limitations explicit.

- [ ] **Step 2: Run full verification**
  Run: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j$(nproc)`
  Expected: PASS.

- [ ] **Step 3: Run full tests**
  Run: `QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
  Expected: PASS.

- [ ] **Step 4: Run smoke checks**
  Run: `bash tests/smoke-gui.sh && bash tests/run-render-smoke.sh`
  Expected: PASS (render smoke only in isolated mode).

- [ ] **Step 5: Commit**
  Run: `git add README.md docs/architecture.md docs/roadmap.md docs/testing.md COMPATIBILITY.md CHANGELOG.md && git commit -m "docs: document native engine workflow and limits"`