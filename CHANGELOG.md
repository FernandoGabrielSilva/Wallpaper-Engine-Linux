# Changelog

All notable changes to this project should be documented here.

The format is based on Keep a Changelog, and versions follow Semantic Versioning when releases begin.

## [Unreleased]

### Added
- `AUDITORIA_TECNICA.md`: real-environment audit (CachyOS/Hyprland/Wayland, Steam Wallpaper Engine install, 250-workshop sample, AzPepoze base motor, current repo state) and hybrid architecture recommendation.
- `COMPATIBILITY.md`: factual compatibility matrix for runtime, formats, scene features, UX, and packaging.
- Root `ROADMAP.md`: product phases aligned with the existing engineering roadmap in `docs/roadmap.md`.
- Native-engine design spec (in progress, not committed before this changelog entry): `docs/superpowers/specs/2026-12-29-native-engine-and-shell-design.md`.
- `protocols/wlr-layer-shell-unstable-v1.xml` (MIT, upstream protocol) for the planned native layer-shell plugin.

### Existing (already in `main`)
- Qt 6/C++ desktop app with Steam Workshop scanning, monitor detection, per-output apply, properties editor, favorites/history, daemon handoff, fullscreen/battery pause policies, CLI diagnostics, and unit tests (`core` passing). See git history and `docs/roadmap.md` for details.

### Known limitations
- No native render engine yet; external AzPepoze engine remains the runtime.
- No tray/single-instance/XDG-autostart UI management yet.
- No CI/release packaging workflows yet.
- No full scene/web parity; no `.pkg`/`.tex` native decoders yet.
- Physical hotplug and non-Hyprland/X11 runtime validation still pending.