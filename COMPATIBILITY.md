# Compatibility Matrix (honest)

> Evidence basis: Rust `lwe-cli diagnose` on local Steam Workshop library
> `/home/nandex/.local/share/Steam/steamapps/workshop/content/431960` (250 projects).
> "Detected/Parsed" != "Rendered correctly".

## Library audit (real)
- Total projects: **250**
- Types: **scene 168**, **video 72**, **web 2**, **unknown 8** (preset/dependency-only entries without main file)
- Scene projects with root `scene.pkg`: **147**
- Resource presence inside sampled/diagnosed pkgs: material/model/scene.json/tex (147), shaders/effects (118), particles (113), audio (80)
- Common main-file mismatch: **147** scene projects declare `scene.json` but actual content is inside `scene.pkg` (handled by resolver).

## Top detected effects (pkg projects)
waterwaves (67), shake (60), pulse (55), waterripple (44), foliagesway (36), opacity (36), Simple_Audio_Bars (28), godrays (28), waterflow (25), blur (23), tint (23), shine (22), vhs (17), blend (16), blurprecise (16), iris (14), scroll (14), spin (12), filmgrain (11), blendgradient (10), perspective (10), tone_mapping (10), pulse_ (9), color_grading (8), colorkey (7) ...

## Matrix

| Capability | Detected | Parsed (Rust) | Loaded | Rendered | Visually validated | Notes |
|---|---:|---:|---:|---:|---:|---|
| `project.json` (scene/video/web/unknown) | Yes | Yes | Yes | N/A | N/A | `lwe-core` loader + tests. |
| PKG container (`PKGV*`) | Yes | Yes | Yes | N/A | N/A | Reads entries/materializes safely. Bunk = PKGV0022/93 entries. |
| Source resolution (`scene.json` vs `scene.pkg`) | Yes | Yes | Yes | N/A | Yes (Bunk) | Handles common missing-main case. |
| Scene JSON object graph (typed) | Yes | Partial | Partial | Partial | No | Rust typed `Scene/SceneObject/EffectRef` (serde, preserves unknown fields); not full animation/particle/property runtime. |
| TEX decode (Rust) | Yes | Partial | Partial | Partial | Partial | TEXB0003/0004 + LZ4 + DXT1/DXT5/RGBA/RG8/R8 + embedded image. Not full format coverage. |
| TEX decode (C++ current engine) | Yes | Partial | Partial | Partial | Partial | TEXB0003 fix applied; still incomplete overall. |
| Image layers (scene) | Yes | Yes | Yes | Partial | Partial | Rendered in multiple real scene projects (batch). |
| Solid/fullscreen/composite/util layers | Yes | Partial | Partial | Partial | No | Placeholder/composition handling in Rust renderer; no real offscreen composite/effect passes. |
| Blend/opacity/transforms/rotation | Yes | Partial | Partial | Partial | No | Alpha + basic blend modes + 2D transform/rotation in Rust/wgpu; masks not implemented. |
| Effect registry (metadata + exec split) | Yes | Yes | N/A | Partial | No | Registry metadata exists; separate executable pass path exists for opacity/tint/blur/blend. |
| Effect format parsing (effect.json/material/fbo/bind/constants) | Yes | Partial | N/A | N/A | No | Rust parser models real structure (passes/materials/fbos/binds/constantshadervalues) and builds execution plans. |
| Plan-driven effect execution (FBO/bind/target graph) | Yes | Partial | Partial | Partial | No | Renderer creates named FBO targets (scale), resolves binds/targets, executes supported mapped shaders (opacity/tint/blur/blur_precise_gaussian/downsample/combine/blend) in plan order; unsupported shaders reported; not WE-accurate. |
| Effects/shaders (FBO passes) | Yes | Partial | Partial | Partial | No | Opacity/Tint/Blur(5x5 box)/Blend passes execute as real WGSL render-target passes on real projects; params/WE semantics incomplete; no visual validation against original. |
| Particles | Yes | No | No | No | No | 113 pkg projects contain particles. |
| Animation/timelines/bindings | Yes | No | No | No | No | Not implemented. |
| Audio playback/reactive | Yes | No | No | No | No | Audio assets common (80 pkgs). |
| User properties | Yes | No | No | No | No | Not wired in Rust renderer. |
| Video wallpapers | Yes | Partial (metadata/path) | C++ path only | C++ path only | No | Rust renderer has no video backend yet. |
| Web wallpapers | Yes | Partial (metadata/path) | C++/external path only | C++/external path only | No | Needs isolated web runtime. |
| Application wallpapers | Yes | No | No | No | No | Unsafe/unsupported; diagnose warns. |
| Wayland/X11 apply | Yes (legacy) | N/A | C++ path | Partial | No | Not migrated to Rust. |

## Bunk (`2134765860`) status (regression test, not project goal)
- Detected/parsed: **yes** (project, PKG, 93 entries, scene.json, 42 objects).
- Rust/wgpu rendered output: **yes, partial PNG** (`/tmp/opencode/lwe-renders/bunk_2134765860.png`, 1280x720) via `lwe-render`.
- Layers composed by Rust renderer: 17 (image + solid + fullscreen placeholders); particle/text unsupported; effects detected but not rendered.
- Per-layer diagnostic PNGs: `/tmp/opencode/lwe-renders/bunk_2134765860_layers.layers/`.
- Visual parity: **no**. Missing real effect passes, masks, composite FBOs, particles, text, animation/audio bindings.
- C++ renderer used for Rust PNG: **no**.

## Universal batch validation (Rust/wgpu)
Rendered PNGs (no C++ renderer) from real Workshop projects:
- `2134765860` (Bunk, scene/pkg, complex effects) -> partial.
- `1116432824` (scene gifscene.pkg) -> rendered (basic).
- `3144072484` (scene pkg) -> rendered (basic).
- `1506331299`, `1570702683`, `1854644945`, `1963120986` (scene pkgs, batch) -> rendered (basic).
Also confirmed generic source resolution for `gifscene.pkg`/`gifscene.json`.

## Known limitations
- Unknown/extra formats are reported by diagnostic but not fully decoded/rendered.
- No guarantee of total compatibility with all Workshop projects (proprietary/Windows-specific behaviors may exist).
- Current Rust renderer is a prototype, not the final engine.
