# Changelog

All notable changes to this project should be documented here.

The format is based on Keep a Changelog, and versions follow Semantic Versioning when releases begin.

## [Unreleased]

### Added
- Rust workspace foundation (`lwe-core`, `lwe-cli`, `lwe-render`) with PKG/project/scene/TEX parsing and a wgpu renderer prototype that can produce a PNG from Bunk scene layers.
- Universal library diagnostic in Rust (`lwe-cli scan|diagnose`) detecting project kinds, pkg resources, effects, and support gaps across local Steam Workshop library.
- Architecture/compatibility/roadmap docs updated with real audit numbers (250 local projects).
- Typed Rust scene graph (`Scene/SceneObject/EffectRef`) preserving unknown fields, plus `EffectRegistry` metadata for top detected effects.
- Rust/wgpu universal composition pass (image/solid/fullscreen/composite placeholders, opacity, basic blend modes, 2D transform/rotation) with per-layer dumps and batch render on real Workshop scenes.
- Render-target pass pipeline in Rust/wgpu (scene/layer ping-pong targets) + executable effect passes (opacity/tint/blur box/alpha-blend) with WGSL and execution logs; tested on real projects (Bunk, 3144072484).
- Generic WE effect format model/parser in Rust (`effect.json`/material/FBO/bind/instance constantshadervalues) with execution-plan builder and real-structure tests (no proprietary code copied).
- Rust renderer now builds EffectExecutionPlans from real scene/pkg effect materials and executes plan passes with named FBOs/binds/targets (wgpu) for supported shader mappings; unsupported passes are reported.

### Added (in progress, feat/native-engine)
- Native `lwe-engine` runtime scaffold (window/layer-shell args, control socket, image/video/web/scene-static rendering).
- Pkg/Tex decoders and cache-only `.pkg` materialization.
- Scene loader/script runtime helpers and sandboxed local web server.
- Precompiled shader resources (`.qsb`), audio/MPRIS helpers, engine control server, isolated render smoke script.
- Tray/single-instance/autostart wiring, pagination UI, expanded settings.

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