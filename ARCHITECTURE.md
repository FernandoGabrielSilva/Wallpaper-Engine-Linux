# Architecture (universal target)

## Goal
Build a universal Linux Wallpaper Engine-compatible runtime in Rust. Bunk (`2134765860`) is only a regression test case, not the architecture target.

## Current reality (2026-12-29)
- **C++/Qt (legacy/active app):** UI, daemon, backend process control, Wayland layer-shell plugin, native `lwe-engine` (image/video/web/simple scene). Still needed until Rust replacement is verified.
- **Rust (new core/runtime):** `lwe-core` (project/pkg/scene/tex parsing + library diagnostic), `lwe-cli` (inspect/scan/diagnose), `lwe-render` (wgpu prototype: renders basic scene image layers to PNG/window). No C++ renderer used by `lwe-render`.

## Universal Rust architecture (target)
### Core (`lwe-core`)
- `ProjectScanner` / `ProjectLoader`: discovers Steam Workshop projects, reads `project.json`, resolves real source (scene.json vs scene.pkg/video/html/gif).
- `ProjectKind` + format adapters: Scene/Video/Web/Application/Unknown.
- `PackageManager` (`PkgArchive`): reads/materializes PKG entries safely.
- `SceneParser`: scene.json -> typed scene graph (objects, layers, transforms, materials, effects, particles, properties).
- `ResourceManager`/`AssetManager`: resolves textures/models/materials/shaders/audio from pkg or loose files; cache.
- `PropertyManager`: project/user properties, defaults, runtime overrides.
- `AnimationManager`/`EventSystem`: timelines, bindings, audio-reactive inputs (planned).
- `Diagnostic`: capability detection and compatibility reporting per project.

### Render (`lwe-render`, evolving to engine runtime)
- `TextureManager` (wgpu textures + CPU decode via TEX/image decoders).
- `MaterialManager`/`ShaderManager` (WGSL/shader translation pipeline, planned).
- `SceneRenderer` (passes): image/solid/fullscreen/composite, blend/opacity/mask, effects, particles, text.
- `VideoRenderer` (GStreamer/ffmpeg backend, planned; not C++).
- `WebRenderer` (isolated web view backend, planned).
- `AudioManager` (playback + spectrum/analysis, planned).
- `CompositionEngine`/`PostProcessingEngine`: ordered passes, FBO chain.

### Linux integration (future Rust + existing C++ bridge during migration)
- Wayland layer-shell output.
- X11 fallback.
- Monitor/output management.
- IPC/control socket for UI/daemon.

## Design rules
- No wallpaper-specific hardcoded behavior.
- Unknown fields/resources must be reported, not silently ignored.
- Shared registries for effects/properties/formats.
- C++ renderer must not be hidden behind Rust results.
- Each claimed capability needs tests and a compatibility-matrix entry.
