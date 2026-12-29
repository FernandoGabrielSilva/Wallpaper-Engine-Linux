# Roadmap

## 2026-12-29 (universal audit + Rust foundation)
- [x] Technical architecture audit (Rust vs C++/external paths) documented.
- [x] Universal library audit via Rust diagnostic (`lwe-cli diagnose`) on local Steam Workshop (250 projects: 168 scene / 72 video / 2 web / 8 unknown).
- [x] Capability inventory: PKG/TEX/shaders/effects/particles/audio/model/material prevalence + top effects extracted.
- [x] Rust workspace (`lwe-core`, `lwe-cli`, `lwe-render`) compiles.
- [x] Rust PKG inspect on real Bunk (`PKGV0022`, 93 entries).
- [x] Rust TEX decoder (TEXB0003/0004 + LZ4 + DXT1/DXT5/RGBA/RG8/R8) initial.
- [x] Rust/wgpu prototype renders Bunk basic image layers to PNG (no C++ renderer).
- [x] Typed scene graph (Rust) + effect registry metadata for top audit effects.
- [x] Universal composition prototype: image/solid/fullscreen/composite placeholders, alpha, blend modes, 2D transform/rotation, per-layer PNG dumps, batch render over real Workshop scenes.
- [x] Render targets + executable WGSL effect passes (opacity/tint/blur/blend) with real execution logs (prototype, not WE-accurate).
- [x] Generic effect format parser/model (effect.json/material/fbos/binds/instance constants) + execution plan (Rust, tested).
- [x] Wire execution plan to GPU compositor (partial): named FBO targets/scales, bind resolution, plan-order execution, unsupported shader diagnostics.
- [ ] WE-accurate shader semantics/constants/texture inputs, composite/fullscreen util layers, mask GPU pass.
- [ ] Real composite/FBO semantics, mask pass in GPU, WE-accurate effect params/shaders.
- [ ] Full typed graph runtime (material/shader/particle/animation/property bindings).
- [ ] Full TEX format coverage + tests against real library samples.
- [ ] Effect registry + render passes (blur/blend/mask/color/opacity/water/shake/etc.).
- [ ] Particles/animation/audio-reactive properties.
- [ ] Video/Web backends in Rust runtime.
- [ ] Wayland/X11 output from Rust runtime.
- [ ] Migrate UI/daemon control to Rust core.
- [ ] Full Bunk visual parity (regression target, not sole target).


This root roadmap summarizes product direction. The detailed engineering backlog lives in `docs/roadmap.md`.

## Phase 0 — Audit (done, 2026-12-29)
- [x] Audit real environment (CachyOS/Hyprland/Wayland, NVIDIA RTX 2060, Qt/Rust/Python/FFmpeg/GStreamer toolchains).
- [x] Audit Steam Wallpaper Engine install and Workshop sample (250 items; scene/video/web mix; `scene.pkg` observed).
- [x] Audit AzPepoze base motor (`/home/nandex/Aplicativos/linux-wallpaperengine-mpris`, read-only).
- [x] Audit current app state (Qt/C++ app builds; `ctest` passes).
- [x] Write `AUDITORIA_TECNICA.md` and `COMPATIBILITY.md`.

## Phase 1 — Own engine foundation (in progress, spec ready)
- [x] Native engine spec: `docs/superpowers/specs/2026-12-29-native-engine-and-shell-design.md`.
- [ ] Implementation plan (`docs/superpowers/plans/2026-12-29-native-engine-implementation.md`) and isolated worktree execution.
- [ ] `PkgArchive` (`.pkg`) with path-traversal protection and tests.
- [ ] `TexDecoder` (`.tex`) with bounds-checked LZ4/BCn/RGBA/RG/R8/sprites/mp4 detection and tests.
- [ ] `lwe-engine` process + control socket compatible with existing daemon.
- [ ] Native Wayland layer-shell plugin (`lwe-layer-shell`) tested in isolated compositor.

## Phase 2 — Native rendering parity (incremental)
- [ ] Image/video/web wallpapers in `lwe-engine` (window + layer-shell).
- [ ] Scene 2D subset: image/text/particles/basic keyframes/user bindings.
- [ ] SceneScript subset (`QJSEngine`, time budget, safe fallback).
- [ ] Audio spectrum + MPRIS hooks for visualizers/web shim.
- [ ] Quick effects and transitions (`.qsb` shaders).

## Phase 3 — Product UX
- [ ] Tray, close/minimize-to-tray, single instance.
- [ ] XDG autostart managed by settings (conflict-safe with systemd user unit).
- [ ] Pagination/sort/active badges.
- [ ] Playlists (interval/day-night), next/prev, persistence.
- [ ] Scene layer/object toggles.

## Phase 4 — Portability & packaging
- [ ] GitHub Actions: build + offscreen tests + lint/format checks.
- [ ] Reproducible packages: AppImage, DEB, RPM, Arch (`PKGBUILD`), checksums.
- [ ] AUR metadata (`.SRCINFO`) preparation; publish only with explicit authorization.
- [ ] Smoke tests on non-CachyOS distro images/containers.

## Phase 5 — Compatibility & hardening
- [ ] Validate on non-Hyprland Wayland compositor and X11.
- [ ] Multi-GPU validation (NVIDIA/AMD/Intel) and software fallback.
- [ ] Physical hotplug validation.
- [ ] Security hardening: sandboxed web content, strict path/range validation, no root, no `Application` wallpapers.
- [ ] Expand compatibility corpus beyond local 250-workshop sample.

## Architectural guardrails
- Do not rewrite everything at once.
- Do not modify Steam Workshop/original assets.
- Do not require Hyprland/KDE/GNOME/Noctalia.
- Do not claim full Wallpaper Engine parity without tests.
- Prefer Rust for new isolated parsers/tools when boundaries are stable; keep working Qt/C++ app/engine path shippable.