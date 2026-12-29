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
| Scene JSON object graph (basic) | Yes | Partial | Partial | Partial | No | Counts objects/effects; not full typed graph yet. |
| TEX decode (Rust) | Yes | Partial | Partial | Partial | Partial | TEXB0003/0004 + LZ4 + DXT1/DXT5/RGBA/RG8/R8 + embedded image. Not full format coverage. |
| TEX decode (C++ current engine) | Yes | Partial | Partial | Partial | Partial | TEXB0003 fix applied; still incomplete overall. |
| Image layers (scene) | Yes | Partial | Yes | Partial | Partial | Rust wgpu prototype rendered 3 Bunk layers to PNG. Not full scene. |
| Solid/fullscreen/composite/util layers | Yes | No | No | No | No | Present in Bunk; not implemented. |
| Blend/opacity/masks | Yes | No | No | No | No | Needed for many scenes. |
| Effects/shaders (FBO passes) | Yes | No | No | No | No | 118 pkg projects contain shaders/effects. |
| Particles | Yes | No | No | No | No | 113 pkg projects contain particles. |
| Animation/timelines/bindings | Yes | No | No | No | No | Not implemented. |
| Audio playback/reactive | Yes | No | No | No | No | Audio assets common (80 pkgs). |
| User properties | Yes | No | No | No | No | Not wired in Rust renderer. |
| Video wallpapers | Yes | Partial (metadata/path) | C++ path only | C++ path only | No | Rust renderer has no video backend yet. |
| Web wallpapers | Yes | Partial (metadata/path) | C++/external path only | C++/external path only | No | Needs isolated web runtime. |
| Application wallpapers | Yes | No | No | No | No | Unsafe/unsupported; diagnose warns. |
| Wayland/X11 apply | Yes (legacy) | N/A | C++ path | Partial | No | Not migrated to Rust. |

## Bunk (`2134765860`) status
- Detected/parsed: **yes** (project, PKG, 93 entries, scene.json, 42 objects).
- Rust/wgpu rendered output: **yes, partial PNG** (`/tmp/opencode/bunk-rust.png`, 1280x720, 3 basic image layers) via `lwe-render`.
- Visual parity: **no**. Missing util layers, effects, masks, particles, text, animation, composition passes.
- C++ renderer used for Rust PNG: **no**.

## Known limitations
- Unknown/extra formats are reported by diagnostic but not fully decoded/rendered.
- No guarantee of total compatibility with all Workshop projects (proprietary/Windows-specific behaviors may exist).
- Current Rust renderer is a prototype, not the final engine.
