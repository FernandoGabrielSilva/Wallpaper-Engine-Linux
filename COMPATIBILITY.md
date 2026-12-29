# Compatibility Matrix

Status legend: `done` (implemented + automated test), `partial` (works for common cases / limited), `planned`, `blocked` (external dependency / unsafe), `n/a`.

This matrix is factual. Do not mark `done` without tests or a reproducible manual validation note.

## Runtime / integration

| Area | Status | Notes |
|---|---|---|
| External engine backend (AzPepoze `linux-wallpaperengine`) | partial | Default-compatible backend in code; handoff/properties/fps/volume/scaling supported. |
| Native engine (`lwe-engine`) | planned | Spec exists (`docs/superpowers/specs/2026-12-29-native-engine-and-shell-design.md`); implementation not landed. |
| Native Wayland layer-shell plugin (`lwe-layer-shell`) | planned | Prototype validated in `/tmp`; not integrated in repo build. |
| Hyprland output detection/events | done | `hyprctl` parser + event handling covered by unit tests; real desktop validated on 2026-12-28. |
| Sway/wlroots output detection (`swaymsg`/`wlr-randr`) | partial | Parsers unit-tested; no real non-Hyprland validation recorded. |
| X11 output detection (`xrandr`) | partial | Parser unit-tested; no real X11 session validation recorded. |
| Multi-monitor per-output wallpapers | partial | Daemon/model supports outputs; real validation on single-output Hyprland session. |
| Hotplug/reconnect | partial | Logic/parsers present; physical hotplug not validated. |
| System tray / single instance / XDG autostart | planned | Specified; not implemented. |

## Wallpaper formats

| Format/type | Status | Notes |
|---|---|---|
| Video (`.mp4`) | partial | Via external engine today; native path planned (Qt Multimedia). |
| Web (`.html`) | partial | Via external engine today; native path planned (Qt WebEngine + local server + shim). |
| Scene (`scene.json`) | partial | External engine only; native parser/runtime planned (2D subset first). |
| Scene package (`scene.pkg`) | planned | PKGV layout audited; decoder not implemented. |
| Texture (`.tex`) | planned | Header/container/compression/sprite layout audited; decoder not implemented. |
| Image wallpapers (png/jpg/gif) | planned | UI/model currently centered on Workshop project types. |
| Application wallpapers | blocked | Not supported (WE 2.9 removed for security). |

## Scene feature parity (target)

| Feature | Status | Notes |
|---|---|---|
| Image layers / origin+scale+angles | planned | Coordinate mapping defined in spec. |
| Text layers / local fonts | planned | |
| Particle systems (basic) | planned | Mapped to QtQuick.Particles subset. |
| Keyframe animations (origin/scale/angles/alpha/color) | planned | Pure-function interpolation planned. |
| User properties (`user` bindings) | partial | Project properties editor exists; scene runtime bindings planned. |
| SceneScript (`update`/`init`/scriptproperties) | planned | QJSEngine sandbox/timeout planned. |
| Audio-reactive scripts (`engine.registerAudioBuffers`) | planned | PulseAudio+FFTW planned. |
| 3D skinned/morph/puppet/physics/HLSL arbitrary | blocked/partial | Not promised as full parity; will be reported as unsupported when missing. |

## Controls / UX

| Feature | Status | Notes |
|---|---|---|
| Library scan/search/type filter | done | Unit-tested. |
| Favorites / history | done | Persisted in config. |
| Properties editor | done | `general.properties`, conditions, colors, sliders, bools, combos. |
| Pagination / sort / active badge | planned | Specified. |
| Playlists (interval/day-night) | planned | Specified. |
| Quick effects (brightness/contrast/saturation/hue/zoom/offset/flip) | planned | Specified. |
| Per-scene object disable | planned | Specified. |

## Current implementation status (2026-12-29, branch feat/native-engine)

- Native runtime `lwe-engine` exists (Qt6/QML): window mode, control socket JSON, basic image/video/web playback, basic static scene layer rendering from `.pkg`/scene.json (materialized to cache), `.tex` decode (RGBA8/RG8/R8/DXT1/DXT5/BC2/LZ4 subset) with cache PNG.
- `PkgArchive`/`PkgReader` extract `.pkg` to cache only; no Workshop writes.
- `lwe-layer-shell` Qt Wayland plugin exists (wlr-layer-shell protocol); protocol smoke test with isolated compositor is still pending.
- Audio spectrum/MPRIS: parsing/helpers and safe start/stop present; real PulseAudio/FFTW capture not fully wired.
- Not yet full parity: particles/effects/scripts full scene runtime, web property shim, transitions/effects applied in QML runtime, isolated weston smoke, packaging CI.

## Packaging / distribution

| Artifact | Status | Notes |
|---|---|---|
| Local install script (`--user/--prefix/--destdir`) | partial | Exists; needs update when native engine lands. |
| Arch PKGBUILD | partial | Exists in `install/`; not validated in clean chroot CI. |
| systemd user unit + desktop entry | partial | Exists. |
| AppImage | planned | No CI workflow yet. |
| DEB | planned | No CI workflow yet. |
| RPM | planned | No CI workflow yet. |
| AUR `.SRCINFO` / publish | planned | Do not publish without explicit authorization. |
| GitHub Actions release pipeline | planned | `.github/workflows/` missing. |
