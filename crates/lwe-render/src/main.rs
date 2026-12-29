use anyhow::{anyhow, Context, Result};
use bytemuck::{Pod, Zeroable};
use image::{ImageBuffer, RgbaImage};
use lwe_core::effect_format::{
    build_execution_plan, EffectExecutionPlan, EffectFile, EffectInstance, MaterialFile,
};
use lwe_core::effects::builtin_effects;
use lwe_core::scene_graph::{is_visible, object_kind, value_f32, vec2, vec3_or_vec2, Scene};
use lwe_core::{decode_tex_file, PkgArchive, WallpaperProject};
use serde_json::Value;
use std::fs;
use std::path::{Path, PathBuf};
use wgpu::util::DeviceExt;

mod effects_pass;
use effects_pass::{
    color_param, f32_param, parse_effect_pass, EffectExecReport, EffectKind, EffectPass,
};

#[repr(C)]
#[derive(Clone, Copy, Pod, Zeroable)]
struct Vertex {
    pos: [f32; 2],
    uv: [f32; 2],
    color: [f32; 4],
}

#[derive(Clone)]
struct CpuTexture {
    width: u32,
    height: u32,
    rgba: Vec<u8>,
}
impl CpuTexture {
    fn solid(r: u8, g: u8, b: u8, a: u8) -> Self {
        Self {
            width: 1,
            height: 1,
            rgba: vec![r, g, b, a],
        }
    }
}

#[derive(Clone, Debug)]
enum BlendMode {
    Normal,
    Additive,
    Multiply,
    Screen,
}
impl BlendMode {
    fn parse(s: &str) -> Self {
        match s.to_lowercase().as_str() {
            "add" | "additive" => Self::Additive,
            "multiply" => Self::Multiply,
            "screen" => Self::Screen,
            _ => Self::Normal,
        }
    }
}

#[derive(Clone)]
struct RenderLayer {
    name: String,
    kind: String,
    texture: CpuTexture,
    x: f32,
    y: f32,
    w: f32,
    h: f32,
    rotation_deg: f32,
    opacity: f32,
    blend: BlendMode,
    visible: bool,
    tint: [f32; 4],
    diagnostics: Vec<String>,
    effects: Vec<EffectPass>,
    effect_reports: Vec<EffectExecReport>,
    effect_plans: Vec<EffectExecutionPlan>,
}

#[derive(Clone)]
struct RenderScene {
    width: f32,
    height: f32,
    layers: Vec<RenderLayer>,
    warnings: Vec<String>,
}

fn main() -> Result<()> {
    let args = std::env::args().skip(1).collect::<Vec<_>>();
    if args.is_empty() {
        eprintln!("usage:");
        eprintln!("  lwe-render <wallpaper-dir-or-pkg> [--out out.png] [--width W] [--height H] [--window]");
        eprintln!("  lwe-render --batch <workshop-root> --out-dir dir [--limit N]");
        std::process::exit(2);
    }
    if args[0] == "--batch" {
        return run_batch(&args[1..]);
    }

    let input = PathBuf::from(&args[0]);
    let mut out_path = PathBuf::from("bunk-render.png");
    let mut width: u32 = 1280;
    let mut height: u32 = 720;
    let mut show_window = false;
    let mut dump_layers = false;
    let mut i = 1;
    while i < args.len() {
        match args[i].as_str() {
            "--out" => {
                out_path = PathBuf::from(&args[i + 1]);
                i += 2;
            }
            "--width" => {
                width = args[i + 1].parse()?;
                i += 2;
            }
            "--height" => {
                height = args[i + 1].parse()?;
                i += 2;
            }
            "--window" => {
                show_window = true;
                i += 1;
            }
            "--dump-layers" => {
                dump_layers = true;
                i += 1;
            }
            _ => {
                i += 1;
            }
        }
    }

    let (scene_path, work_dir) = resolve_scene(&input)?;
    let mut scene = load_scene(&scene_path)?;
    println!("scene: {}", scene_path.display());
    println!("work_dir: {}", work_dir.display());
    println!("scene_size: {}x{}", scene.width, scene.height);
    println!("layers loaded: {}", scene.layers.len());
    for (idx, l) in scene.layers.iter().enumerate() {
        println!(" - [{}] {} kind={} tex={}x{} pos=({:.1},{:.1}) size=({:.1},{:.1}) rot={:.1} opacity={:.2} blend={:?}", idx, l.name, l.kind, l.texture.width, l.texture.height, l.x,l.y,l.w,l.h,l.rotation_deg,l.opacity,l.blend);
        for d in &l.diagnostics {
            println!("    ! {d}");
        }
    }
    for w in &scene.warnings {
        println!("warning: {w}");
    }
    print_effect_registry_summary();

    let rgba = render_scene(&mut scene, width, height)?;
    save_rgba(&out_path, width, height, &rgba)?;
    println!("rendered: {}", out_path.display());
    println!("renderer: Rust + wgpu (no C++ renderer)");

    if dump_layers {
        dump_layer_images(&scene, width, height, &out_path)?;
    }

    if show_window {
        show_window_image(width, height, &rgba, "lwe-render (Rust/wgpu)")?;
    }
    Ok(())
}

fn resolve_scene(input: &Path) -> Result<(PathBuf, PathBuf)> {
    if input.is_file() && input.extension().and_then(|s| s.to_str()) == Some("pkg") {
        let pkg = PkgArchive::open(input).map_err(|e| anyhow!(e))?;
        let cache = std::env::var_os("XDG_CACHE_HOME")
            .map(PathBuf::from)
            .unwrap_or_else(|| {
                std::env::var_os("HOME")
                    .map(|h| PathBuf::from(h).join(".cache"))
                    .unwrap_or_else(|| PathBuf::from(".cache"))
            });
        let out = cache
            .join("linux-wallpaper-engine")
            .join("rust-pkg")
            .join(input.file_stem().and_then(|s| s.to_str()).unwrap_or("pkg"));
        let _ = fs::remove_dir_all(&out);
        pkg.materialize(&out).map_err(|e| anyhow!(e))?;
        // generic: scene.json, gifscene.json, or first json in root
        for name in ["scene.json", "gifscene.json"] {
            let c = out.join(name);
            if c.exists() {
                return Ok((c, out));
            }
        }
        if let Ok(rd) = fs::read_dir(&out) {
            for e in rd.flatten() {
                let p = e.path();
                if p.extension().and_then(|s| s.to_str()) == Some("json") {
                    if let Some(stem) = p.file_stem().and_then(|s| s.to_str()) {
                        if stem.contains("scene") {
                            return Ok((p, out));
                        }
                    }
                }
            }
        }
        return Ok((out.join("scene.json"), out));
    }
    if input.is_dir() {
        let proj = WallpaperProject::load_dir(input).map_err(|e| anyhow!(e))?;
        if let Some(main) = proj.resolve_source() {
            if main.extension().and_then(|s| s.to_str()) == Some("pkg") {
                return resolve_scene(&main);
            }
            if main.exists() {
                return Ok((main, input.to_path_buf()));
            }
        }
        let pkg = input.join("scene.pkg");
        if pkg.exists() {
            return resolve_scene(&pkg);
        }
        return Err(anyhow!("no scene source in {}", input.display()));
    }
    Err(anyhow!("unsupported input: {}", input.display()))
}

fn load_texture(path: &Path) -> Result<CpuTexture> {
    let ext = path
        .extension()
        .and_then(|s| s.to_str())
        .unwrap_or("")
        .to_lowercase();
    if ext == "tex" {
        let img = decode_tex_file(path).map_err(|e| anyhow!(e))?;
        return Ok(CpuTexture {
            width: img.width,
            height: img.height,
            rgba: img.rgba,
        });
    }
    let img = image::open(path)
        .with_context(|| format!("open image {}", path.display()))?
        .to_rgba8();
    Ok(CpuTexture {
        width: img.width(),
        height: img.height(),
        rgba: img.into_raw(),
    })
}

fn resolve_texture_file(scene_dir: &Path, material_path: &str) -> Option<PathBuf> {
    let mat_path = scene_dir.join(material_path);
    let raw = fs::read_to_string(&mat_path).ok()?;
    let mat: Value = serde_json::from_str(&raw).ok()?;
    let passes = mat.get("passes")?.as_array()?;
    for p in passes {
        let textures = p.get("textures").and_then(|t| t.as_array());
        let Some(textures) = textures else {
            continue;
        };
        for t in textures {
            let name = t.as_str().unwrap_or("").trim();
            if name.is_empty() || name == "_rt_FullFrameBuffer" || name == "_rt_ImageLayerComposite"
            {
                continue;
            }
            let base = scene_dir.join("materials").join(name);
            for ext in [".tex", ".png", ".jpg", ".jpeg", ".gif", ".webp"] {
                let c2 = PathBuf::from(format!("{}{}", base.display(), ext));
                if c2.exists() {
                    return Some(c2);
                }
                let c = base.with_extension(ext.trim_start_matches('.'));
                if c.exists() {
                    return Some(c);
                }
            }
            let direct = scene_dir.join(name);
            if direct.exists() {
                return Some(direct);
            }
            if base.exists() {
                return Some(base);
            }
        }
    }
    None
}

fn resolve_object_image(scene_dir: &Path, obj: &lwe_core::SceneObject) -> Option<PathBuf> {
    let image = obj.image.as_deref().unwrap_or("").trim();
    if image.is_empty() {
        return None;
    }
    let direct = scene_dir.join(image);
    if !direct.exists() {
        return None;
    }
    if direct.extension().and_then(|s| s.to_str()) == Some("json") {
        let raw = fs::read_to_string(&direct).ok()?;
        let model: Value = serde_json::from_str(&raw).ok()?;
        let mat = model
            .get("material")
            .and_then(|v| v.as_str())
            .unwrap_or("")
            .trim();
        if mat.is_empty() {
            return None;
        }
        return resolve_texture_file(scene_dir, mat);
    }
    Some(direct)
}

fn parse_color(v: &Option<Value>) -> [f32; 4] {
    let Some(v) = v else {
        return [1.0, 1.0, 1.0, 1.0];
    };
    match v {
        Value::Array(a) => {
            let r = a.get(0).and_then(|x| x.as_f64()).unwrap_or(1.0) as f32;
            let g = a.get(1).and_then(|x| x.as_f64()).unwrap_or(1.0) as f32;
            let b = a.get(2).and_then(|x| x.as_f64()).unwrap_or(1.0) as f32;
            let a = a.get(3).and_then(|x| x.as_f64()).unwrap_or(1.0) as f32;
            // WE colors are often 0-255 or 0-1
            let norm = |x: f32| if x > 1.0 { x / 255.0 } else { x };
            [
                norm(r),
                norm(g),
                norm(b),
                if a > 1.0 { a / 255.0 } else { a },
            ]
        }
        Value::String(s) => {
            let parts: Vec<f32> = s
                .split_whitespace()
                .filter_map(|x| x.parse().ok())
                .collect();
            if parts.len() >= 3 {
                let norm = |x: f32| if x > 1.0 { x / 255.0 } else { x };
                return [
                    norm(parts[0]),
                    norm(parts[1]),
                    norm(parts[2]),
                    parts.get(3).copied().map(norm).unwrap_or(1.0),
                ];
            }
            [1.0, 1.0, 1.0, 1.0]
        }
        _ => [1.0, 1.0, 1.0, 1.0],
    }
}

fn load_effect_plan(
    scene_dir: &Path,
    effect_ref: &lwe_core::scene_graph::EffectRef,
) -> Option<EffectExecutionPlan> {
    let file = effect_ref.file.clone().unwrap_or_default();
    if file.is_empty() {
        return None;
    }
    let eff_path = scene_dir.join(file.replace('\\', "/"));
    let eff = EffectFile::from_file(&eff_path).ok()?;
    let inst_val = serde_json::to_value(effect_ref).ok()?;
    let instance: EffectInstance = serde_json::from_value(inst_val).ok()?;
    let eff_dir = eff_path
        .parent()
        .map(|p| p.to_path_buf())
        .unwrap_or_else(|| scene_dir.to_path_buf());
    let plan = build_execution_plan(
        &eff,
        Some(&instance),
        &|mat_name| {
            let mat_rel = mat_name.replace('\\', "/");
            let candidates = [
                eff_dir.join(&mat_rel),
                scene_dir.join(&mat_rel),
                scene_dir.join("materials").join(&mat_rel),
            ];
            for c in candidates {
                if c.exists() {
                    if let Ok(raw) = fs::read_to_string(&c) {
                        if let Ok(m) = MaterialFile::from_json_str(&raw) {
                            return Some(m);
                        }
                    }
                }
            }
            None
        },
        &|shader| {
            let s = shader.to_lowercase();
            matches!(
                s.as_str(),
                "effects/opacity"
                    | "effects/tint"
                    | "effects/blur"
                    | "effects/blurprecise"
                    | "effects/blur_gaussian"
                    | "effects/blur_downsample4"
                    | "effects/blur_combine"
                    | "effects/blend"
                    | "effects/blendgradient"
            )
        },
    );
    Some(plan)
}

fn load_scene(scene_path: &Path) -> Result<RenderScene> {
    let raw =
        fs::read_to_string(scene_path).with_context(|| format!("read {}", scene_path.display()))?;
    let scene = Scene::from_json_str(&raw).map_err(|e| anyhow!(e))?;
    let scene_dir = scene_path.parent().unwrap_or(Path::new("."));

    // infer scene size
    let mut scene_w = 1920.0f32;
    let mut scene_h = 1080.0f32;
    for o in &scene.objects {
        let origin = vec2(&o.origin, [0.0, 0.0]);
        let scale = vec2(&o.scale, [1.0, 1.0]);
        let size = vec2(&o.size, [0.0, 0.0]);
        let w = size[0] * scale[0].abs();
        let h = size[1] * scale[1].abs();
        scene_w = scene_w.max(origin[0] + w / 2.0);
        scene_h = scene_h.max(origin[1] + h / 2.0);
    }
    if (1900.0..=1940.0).contains(&scene_w) {
        scene_w = 1920.0;
    }
    if (1060.0..=1100.0).contains(&scene_h) {
        scene_h = 1080.0;
    }

    let mut layers = Vec::new();
    let mut warnings = Vec::new();
    for o in &scene.objects {
        let name = o.name.clone().unwrap_or_default();
        if !is_visible(&o.visible) {
            continue;
        }
        let kind = object_kind(o).to_string();
        let origin = vec2(&o.origin, [0.0, 0.0]);
        let scale = vec2(&o.scale, [1.0, 1.0]);
        let mut size = vec2(&o.size, [0.0, 0.0]);
        let angles = vec3_or_vec2(&o.angles, [0.0, 0.0, 0.0]);
        let alpha = value_f32(&o.alpha, 1.0);
        let tint = parse_color(&o.color);

        // Determine size fallback
        if size[0] <= 0.0 || size[1] <= 0.0 {
            if kind == "fullscreen" || kind == "solid" || kind == "composite" {
                size = [scene_w, scene_h];
            }
        }
        let w = size[0] * scale[0].abs();
        let h = size[1] * scale[1].abs();
        if w <= 0.0 || h <= 0.0 {
            continue;
        }

        let mut diagnostics = Vec::new();
        let mut effects: Vec<EffectPass> = Vec::new();
        let mut effect_reports: Vec<EffectExecReport> = Vec::new();
        let mut effect_plans: Vec<EffectExecutionPlan> = Vec::new();
        if !o.effects.is_empty() {
            for e in &o.effects {
                let display_name = e
                    .name
                    .clone()
                    .or_else(|| e.file.clone())
                    .unwrap_or_else(|| "unknown".into());
                let file_name = e.file.clone().unwrap_or_default();
                // params: merge effect extra + passes[0] values when present
                let mut params = serde_json::json!({});
                if let Some(obj) = params.as_object_mut() {
                    for (k, v) in &e.extra {
                        obj.insert(k.clone(), v.clone());
                    }
                    if let Some(first) = e.passes.first() {
                        obj.insert("pass0".into(), first.clone());
                    }
                }

                if let Some(plan) = load_effect_plan(scene_dir, e) {
                    let supported = plan
                        .passes
                        .iter()
                        .filter(|p| p.supported_by_runtime)
                        .count();
                    let total = plan.passes.len();
                    diagnostics.push(format!(
                        "effect plan: {} (passes {}/{}, fbos={})",
                        plan.metadata.original_id,
                        supported,
                        total,
                        plan.fbos.len()
                    ));
                    for w in &plan.warnings {
                        diagnostics.push(format!("plan warning: {w}"));
                    }
                    // queue executable simple passes (fallback/legacy) from plan when shader is supported
                    let mut queued_any = false;
                    for rp in &plan.passes {
                        if rp.supported_by_runtime {
                            let shader = rp.shader.clone().unwrap_or_default();
                            if let Some(pass) = parse_effect_pass(
                                &shader,
                                serde_json::json!({"plan":true,"shader":shader,"constants":rp.constants,"instance_constants":rp.instance_constants,"combos":rp.combos}),
                            ) {
                                effects.push(EffectPass {
                                    name: plan.metadata.display_name.clone(),
                                    ..pass
                                });
                                effect_reports.push(EffectExecReport {
                                    name: plan.metadata.display_name.clone(),
                                    executed: false,
                                    reason: "queued(plan)".into(),
                                });
                                queued_any = true;
                            }
                        }
                    }
                    if !queued_any {
                        effect_reports.push(EffectExecReport {
                            name: display_name.clone(),
                            executed: false,
                            reason: "no runtime-supported passes in plan".into(),
                        });
                    }
                    effect_plans.push(plan);
                } else {
                    let parsed = parse_effect_pass(&file_name, params.clone())
                        .or_else(|| parse_effect_pass(&display_name, params.clone()));
                    if let Some(mut pass) = parsed {
                        if pass.name.is_empty() || pass.name == "unknown" {
                            pass.name = display_name.clone();
                        }
                        pass.name = if !display_name.is_empty() {
                            display_name.clone()
                        } else {
                            file_name.clone()
                        };
                        effects.push(pass);
                        effect_reports.push(EffectExecReport {
                            name: display_name.clone(),
                            executed: false,
                            reason: "queued".into(),
                        });
                    } else {
                        diagnostics.push(format!(
                            "effect not implemented: {}",
                            if !file_name.is_empty() {
                                file_name.clone()
                            } else {
                                display_name.clone()
                            }
                        ));
                        effect_reports.push(EffectExecReport {
                            name: display_name.clone(),
                            executed: false,
                            reason: "not implemented".into(),
                        });
                    }
                }
            }
            if !effects.is_empty() {
                diagnostics.push(format!(
                    "effects queued ({}): {}",
                    effects.len(),
                    effects
                        .iter()
                        .map(|e| e.name.as_str())
                        .collect::<Vec<_>>()
                        .join(", ")
                ));
            }
        }
        if kind == "particle" || kind == "text" || kind == "sound" {
            diagnostics.push(format!("object kind '{}' not rendered", kind));
            continue;
        }

        let texture = match kind.as_str() {
            "image" => {
                if let Some(img_path) = resolve_object_image(scene_dir, o) {
                    match load_texture(&img_path) {
                        Ok(t) => t,
                        Err(e) => {
                            diagnostics.push(format!("texture load failed: {e}"));
                            CpuTexture::solid(255, 0, 255, 255)
                        }
                    }
                } else {
                    diagnostics.push("no resolvable image texture".into());
                    continue;
                }
            }
            "solid" => {
                let c = tint;
                CpuTexture::solid(
                    (c[0] * 255.0) as u8,
                    (c[1] * 255.0) as u8,
                    (c[2] * 255.0) as u8,
                    255,
                )
            }
            "fullscreen" | "composite" => {
                // try image/material first, fallback to transparent placeholder
                if let Some(img_path) = resolve_object_image(scene_dir, o) {
                    match load_texture(&img_path) {
                        Ok(t) => t,
                        Err(e) => {
                            diagnostics.push(format!("texture load failed: {e}"));
                            CpuTexture::solid(30, 30, 30, 255)
                        }
                    }
                } else {
                    diagnostics.push(format!(
                        "{} layer has no direct image; rendered as placeholder",
                        kind
                    ));
                    CpuTexture::solid(20, 20, 20, 255)
                }
            }
            _ => {
                diagnostics.push(format!("unsupported kind '{}'", kind));
                continue;
            }
        };

        // WE origin is center, y up. Map to top-left y down.
        let x = origin[0] - w / 2.0;
        let y = (scene_h - origin[1]) - h / 2.0;
        // mask (generic): look for common keys
        let mask = ["mask", "ma", "maskimage", "mask_texture"]
            .iter()
            .find_map(|k| {
                o.extra.get(*k).and_then(|v| v.as_str()).and_then(|p| {
                    let path = scene_dir.join(p);
                    if path.exists() {
                        load_texture(&path).ok()
                    } else {
                        None
                    }
                })
            });

        let mut texture = texture;
        if let Some(mask_tex) = &mask {
            if mask_tex.width == texture.width && mask_tex.height == texture.height {
                for i in 0..(texture.width * texture.height) as usize {
                    let m = &mask_tex.rgba[i * 4..i * 4 + 4];
                    let luma =
                        (0.299 * m[0] as f32 + 0.587 * m[1] as f32 + 0.114 * m[2] as f32) / 255.0;
                    let ma = (m[3] as f32 / 255.0).max(luma);
                    let a = texture.rgba[i * 4 + 3] as f32 / 255.0;
                    texture.rgba[i * 4 + 3] = ((a * ma) * 255.0).clamp(0.0, 255.0) as u8;
                }
                diagnostics.push("mask applied (CPU alpha multiply, same-size)".into());
            } else {
                diagnostics.push(format!(
                    "mask texture size mismatch ({}x{} vs {}x{}), mask not applied",
                    mask_tex.width, mask_tex.height, texture.width, texture.height
                ));
            }
        }

        let blend = o
            .extra
            .get("blend")
            .and_then(|v| v.as_str())
            .map(BlendMode::parse)
            .unwrap_or(BlendMode::Normal);
        layers.push(RenderLayer {
            name,
            kind,
            texture,
            x,
            y,
            w,
            h,
            rotation_deg: angles[2],
            opacity: alpha.clamp(0.0, 1.0),
            blend,
            visible: true,
            tint: [1.0, 1.0, 1.0, 1.0],
            diagnostics,
            effects,
            effect_reports,
            effect_plans,
        });
    }

    if layers.is_empty() {
        warnings.push("no renderable layers produced (scene may require unsupported effect/util/particle passes)".into());
    }
    // report unsupported object kinds
    let mut unsupported: Vec<String> = scene
        .objects
        .iter()
        .map(|o| object_kind(o).to_string())
        .filter(|k| ["particle", "text", "sound", "unknown"].contains(&k.as_str()))
        .collect();
    unsupported.sort();
    unsupported.dedup();
    if !unsupported.is_empty() {
        warnings.push(format!(
            "unsupported object kinds present: {}",
            unsupported.join(", ")
        ));
    }

    Ok(RenderScene {
        width: scene_w,
        height: scene_h,
        layers,
        warnings,
    })
}

fn blend_state(mode: &BlendMode) -> wgpu::BlendState {
    match mode {
        BlendMode::Normal => wgpu::BlendState::ALPHA_BLENDING,
        BlendMode::Additive => wgpu::BlendState {
            color: wgpu::BlendComponent {
                src_factor: wgpu::BlendFactor::SrcAlpha,
                dst_factor: wgpu::BlendFactor::One,
                operation: wgpu::BlendOperation::Add,
            },
            alpha: wgpu::BlendComponent {
                src_factor: wgpu::BlendFactor::One,
                dst_factor: wgpu::BlendFactor::OneMinusSrcAlpha,
                operation: wgpu::BlendOperation::Add,
            },
        },
        BlendMode::Multiply => wgpu::BlendState {
            color: wgpu::BlendComponent {
                src_factor: wgpu::BlendFactor::Dst,
                dst_factor: wgpu::BlendFactor::OneMinusSrcAlpha,
                operation: wgpu::BlendOperation::Add,
            },
            alpha: wgpu::BlendComponent {
                src_factor: wgpu::BlendFactor::One,
                dst_factor: wgpu::BlendFactor::OneMinusSrcAlpha,
                operation: wgpu::BlendOperation::Add,
            },
        },
        BlendMode::Screen => wgpu::BlendState {
            color: wgpu::BlendComponent {
                src_factor: wgpu::BlendFactor::One,
                dst_factor: wgpu::BlendFactor::OneMinusSrc,
                operation: wgpu::BlendOperation::Add,
            },
            alpha: wgpu::BlendComponent {
                src_factor: wgpu::BlendFactor::One,
                dst_factor: wgpu::BlendFactor::OneMinusSrcAlpha,
                operation: wgpu::BlendOperation::Add,
            },
        },
    }
}

fn make_pipeline(
    device: &wgpu::Device,
    layout: &wgpu::PipelineLayout,
    shader: &wgpu::ShaderModule,
    format: wgpu::TextureFormat,
    mode: &BlendMode,
) -> wgpu::RenderPipeline {
    device.create_render_pipeline(&wgpu::RenderPipelineDescriptor {
        label: Some("pipeline"),
        layout: Some(layout),
        vertex: wgpu::VertexState {
            module: shader,
            entry_point: "vs_main",
            buffers: &[wgpu::VertexBufferLayout {
                array_stride: std::mem::size_of::<Vertex>() as u64,
                step_mode: wgpu::VertexStepMode::Vertex,
                attributes: &[
                    wgpu::VertexAttribute {
                        offset: 0,
                        shader_location: 0,
                        format: wgpu::VertexFormat::Float32x2,
                    },
                    wgpu::VertexAttribute {
                        offset: 8,
                        shader_location: 1,
                        format: wgpu::VertexFormat::Float32x2,
                    },
                    wgpu::VertexAttribute {
                        offset: 16,
                        shader_location: 2,
                        format: wgpu::VertexFormat::Float32x4,
                    },
                ],
            }],
            compilation_options: Default::default(),
        },
        fragment: Some(wgpu::FragmentState {
            module: shader,
            entry_point: "fs_main",
            targets: &[Some(wgpu::ColorTargetState {
                format,
                blend: Some(blend_state(mode)),
                write_mask: wgpu::ColorWrites::ALL,
            })],
            compilation_options: Default::default(),
        }),
        primitive: wgpu::PrimitiveState::default(),
        depth_stencil: None,
        multisample: wgpu::MultisampleState::default(),
        multiview: None,
        cache: None,
    })
}

fn rotate_point(px: f32, py: f32, cx: f32, cy: f32, deg: f32) -> [f32; 2] {
    let rad = deg.to_radians();
    let (s, c) = rad.sin_cos();
    let dx = px - cx;
    let dy = py - cy;
    [cx + dx * c - dy * s, cy + dx * s + dy * c]
}

struct GpuTarget {
    texture: wgpu::Texture,
    view: wgpu::TextureView,
    width: u32,
    height: u32,
}

fn make_target(device: &wgpu::Device, width: u32, height: u32, label: &str) -> GpuTarget {
    let texture = device.create_texture(&wgpu::TextureDescriptor {
        label: Some(label),
        size: wgpu::Extent3d {
            width,
            height,
            depth_or_array_layers: 1,
        },
        mip_level_count: 1,
        sample_count: 1,
        dimension: wgpu::TextureDimension::D2,
        format: wgpu::TextureFormat::Rgba8UnormSrgb,
        usage: wgpu::TextureUsages::RENDER_ATTACHMENT
            | wgpu::TextureUsages::TEXTURE_BINDING
            | wgpu::TextureUsages::COPY_SRC,
        view_formats: &[],
    });
    let view = texture.create_view(&Default::default());
    GpuTarget {
        texture,
        view,
        width,
        height,
    }
}

fn make_pipeline_fmt(
    device: &wgpu::Device,
    layout: &wgpu::PipelineLayout,
    shader: &wgpu::ShaderModule,
    format: wgpu::TextureFormat,
    mode: &BlendMode,
    label: &str,
) -> wgpu::RenderPipeline {
    device.create_render_pipeline(&wgpu::RenderPipelineDescriptor {
        label: Some(label),
        layout: Some(layout),
        vertex: wgpu::VertexState {
            module: shader,
            entry_point: "vs_main",
            buffers: &[wgpu::VertexBufferLayout {
                array_stride: std::mem::size_of::<Vertex>() as u64,
                step_mode: wgpu::VertexStepMode::Vertex,
                attributes: &[
                    wgpu::VertexAttribute {
                        offset: 0,
                        shader_location: 0,
                        format: wgpu::VertexFormat::Float32x2,
                    },
                    wgpu::VertexAttribute {
                        offset: 8,
                        shader_location: 1,
                        format: wgpu::VertexFormat::Float32x2,
                    },
                    wgpu::VertexAttribute {
                        offset: 16,
                        shader_location: 2,
                        format: wgpu::VertexFormat::Float32x4,
                    },
                ],
            }],
            compilation_options: Default::default(),
        },
        fragment: Some(wgpu::FragmentState {
            module: shader,
            entry_point: "fs_main",
            targets: &[Some(wgpu::ColorTargetState {
                format,
                blend: Some(blend_state(mode)),
                write_mask: wgpu::ColorWrites::ALL,
            })],
            compilation_options: Default::default(),
        }),
        primitive: wgpu::PrimitiveState::default(),
        depth_stencil: None,
        multisample: wgpu::MultisampleState::default(),
        multiview: None,
        cache: None,
    })
}

fn quad_vertices(
    x0: f32,
    y0: f32,
    x1: f32,
    y1: f32,
    out_w: u32,
    out_h: u32,
    rotation_deg: f32,
    color: [f32; 4],
) -> [Vertex; 6] {
    let to_ndc = |x: f32, y: f32| -> [f32; 2] {
        [
            (x / out_w as f32) * 2.0 - 1.0,
            1.0 - (y / out_h as f32) * 2.0,
        ]
    };
    let cx = (x0 + x1) / 2.0;
    let cy = (y0 + y1) / 2.0;
    let p00 = rotate_point(x0, y0, cx, cy, rotation_deg);
    let p10 = rotate_point(x1, y0, cx, cy, rotation_deg);
    let p01 = rotate_point(x0, y1, cx, cy, rotation_deg);
    let p11 = rotate_point(x1, y1, cx, cy, rotation_deg);
    [
        Vertex {
            pos: to_ndc(p00[0], p00[1]),
            uv: [0.0, 0.0],
            color,
        },
        Vertex {
            pos: to_ndc(p01[0], p01[1]),
            uv: [0.0, 1.0],
            color,
        },
        Vertex {
            pos: to_ndc(p10[0], p10[1]),
            uv: [1.0, 0.0],
            color,
        },
        Vertex {
            pos: to_ndc(p10[0], p10[1]),
            uv: [1.0, 0.0],
            color,
        },
        Vertex {
            pos: to_ndc(p01[0], p01[1]),
            uv: [0.0, 1.0],
            color,
        },
        Vertex {
            pos: to_ndc(p11[0], p11[1]),
            uv: [1.0, 1.0],
            color,
        },
    ]
}

fn full_quad(color: [f32; 4]) -> [Vertex; 6] {
    [
        Vertex {
            pos: [-1.0, -1.0],
            uv: [0.0, 1.0],
            color,
        },
        Vertex {
            pos: [-1.0, 1.0],
            uv: [0.0, 0.0],
            color,
        },
        Vertex {
            pos: [1.0, -1.0],
            uv: [1.0, 1.0],
            color,
        },
        Vertex {
            pos: [1.0, -1.0],
            uv: [1.0, 1.0],
            color,
        },
        Vertex {
            pos: [-1.0, 1.0],
            uv: [0.0, 0.0],
            color,
        },
        Vertex {
            pos: [1.0, 1.0],
            uv: [1.0, 0.0],
            color,
        },
    ]
}

fn draw_textured_quad(
    device: &wgpu::Device,
    encoder: &mut wgpu::CommandEncoder,
    target: &wgpu::TextureView,
    pipeline: &wgpu::RenderPipeline,
    bind_layout: &wgpu::BindGroupLayout,
    sampler: &wgpu::Sampler,
    src_texture: &wgpu::TextureView,
    vertices: &[Vertex; 6],
    uniforms: [f32; 4],
    load: wgpu::LoadOp<wgpu::Color>,
) {
    let vb = device.create_buffer_init(&wgpu::util::BufferInitDescriptor {
        label: Some("vb"),
        contents: bytemuck::cast_slice(vertices),
        usage: wgpu::BufferUsages::VERTEX,
    });
    let ub = device.create_buffer_init(&wgpu::util::BufferInitDescriptor {
        label: Some("ub"),
        contents: bytemuck::cast_slice(&uniforms),
        usage: wgpu::BufferUsages::UNIFORM,
    });
    let bg = device.create_bind_group(&wgpu::BindGroupDescriptor {
        label: Some("bg"),
        layout: bind_layout,
        entries: &[
            wgpu::BindGroupEntry {
                binding: 0,
                resource: wgpu::BindingResource::TextureView(src_texture),
            },
            wgpu::BindGroupEntry {
                binding: 1,
                resource: wgpu::BindingResource::Sampler(sampler),
            },
            wgpu::BindGroupEntry {
                binding: 2,
                resource: ub.as_entire_binding(),
            },
        ],
    });
    let mut rp = encoder.begin_render_pass(&wgpu::RenderPassDescriptor {
        label: Some("rp"),
        color_attachments: &[Some(wgpu::RenderPassColorAttachment {
            view: target,
            resolve_target: None,
            ops: wgpu::Operations {
                load,
                store: wgpu::StoreOp::Store,
            },
        })],
        depth_stencil_attachment: None,
        occlusion_query_set: None,
        timestamp_writes: None,
    });
    rp.set_pipeline(pipeline);
    rp.set_bind_group(0, &bg, &[]);
    rp.set_vertex_buffer(0, vb.slice(..));
    rp.draw(0..6, 0..1);
}

fn upload_cpu_texture(
    device: &wgpu::Device,
    queue: &wgpu::Queue,
    tex: &CpuTexture,
    label: &str,
) -> wgpu::Texture {
    let texture = device.create_texture(&wgpu::TextureDescriptor {
        label: Some(label),
        size: wgpu::Extent3d {
            width: tex.width.max(1),
            height: tex.height.max(1),
            depth_or_array_layers: 1,
        },
        mip_level_count: 1,
        sample_count: 1,
        dimension: wgpu::TextureDimension::D2,
        format: wgpu::TextureFormat::Rgba8UnormSrgb,
        usage: wgpu::TextureUsages::TEXTURE_BINDING | wgpu::TextureUsages::COPY_DST,
        view_formats: &[],
    });
    queue.write_texture(
        wgpu::ImageCopyTexture {
            texture: &texture,
            mip_level: 0,
            origin: wgpu::Origin3d::ZERO,
            aspect: wgpu::TextureAspect::All,
        },
        &tex.rgba,
        wgpu::ImageDataLayout {
            offset: 0,
            bytes_per_row: Some(4 * tex.width.max(1)),
            rows_per_image: Some(tex.height.max(1)),
        },
        wgpu::Extent3d {
            width: tex.width.max(1),
            height: tex.height.max(1),
            depth_or_array_layers: 1,
        },
    );
    texture
}

fn fbo_scale(v: &Option<serde_json::Value>) -> f32 {
    match v {
        Some(serde_json::Value::Number(n)) => n.as_f64().unwrap_or(1.0) as f32,
        Some(serde_json::Value::String(s)) => s.parse().unwrap_or(1.0),
        _ => 1.0,
    }
}

fn plan_shader_to_kind(shader: &str) -> Option<EffectKind> {
    let s = shader.to_lowercase().replace('\\', "/");
    let last = s.rsplit('/').next().unwrap_or(&s);
    match last {
        "opacity" => Some(EffectKind::Opacity),
        "tint" => Some(EffectKind::Tint),
        "blur"
        | "blurprecise"
        | "blur_gaussian"
        | "blur_precise_gaussian"
        | "blur_downsample4"
        | "blur_combine" => Some(EffectKind::Blur),
        "blend" | "blendgradient" => Some(EffectKind::Blend),
        _ => None,
    }
}

fn execute_effect_plan(
    device: &wgpu::Device,
    queue: &wgpu::Queue,
    bind_layout: &wgpu::BindGroupLayout,
    sampler: &wgpu::Sampler,
    effect_shader: &wgpu::ShaderModule,
    plan: &EffectExecutionPlan,
    layer_name: &str,
    base_input: &GpuTarget,
    ping_a: &GpuTarget,
    ping_b: &GpuTarget,
) -> (bool, Vec<String>) {
    use std::collections::HashMap;
    let mut logs = Vec::new();
    let mut targets: HashMap<String, GpuTarget> = HashMap::new();
    // create declared FBOs
    for fbo in &plan.fbos {
        let Some(name) = fbo.name.clone() else {
            continue;
        };
        let scale = fbo_scale(&fbo.scale).max(1.0);
        let w = ((base_input.width as f32) / scale).max(1.0).round() as u32;
        let h = ((base_input.height as f32) / scale).max(1.0).round() as u32;
        targets.insert(
            name.clone(),
            make_target(device, w.max(1), h.max(1), &format!("fbo:{name}")),
        );
        logs.push(format!(
            "fbo created: {name} {}x{} (scale {})",
            w.max(1),
            h.max(1),
            scale
        ));
    }

    let mut current_is_a = true;
    let mut wrote_any = false;
    for pass in &plan.passes {
        let Some(shader) = pass.shader.as_deref() else {
            logs.push(format!("pass {}: missing shader", pass.index));
            continue;
        };
        let Some(kind) = plan_shader_to_kind(shader) else {
            logs.push(format!(
                "pass {}: unsupported shader {}",
                pass.index, shader
            ));
            continue;
        };

        let bind_name = pass
            .binds
            .first()
            .and_then(|b| b.name.clone())
            .unwrap_or_default();
        let output_name = pass.target.clone();
        if let Some(ref tname) = output_name {
            if !targets.contains_key(tname) {
                targets.insert(
                    tname.clone(),
                    make_target(
                        device,
                        base_input.width,
                        base_input.height,
                        &format!("target:{tname}"),
                    ),
                );
                logs.push(format!("target created implicitly: {tname}"));
            }
        }

        // resolve input
        let input_target: &GpuTarget = if bind_name == "previous" || bind_name.is_empty() {
            if wrote_any {
                if current_is_a {
                    ping_a
                } else {
                    ping_b
                }
            } else {
                base_input
            }
        } else if let Some(t) = targets.get(&bind_name) {
            t
        } else {
            logs.push(format!(
                "pass {}: bind '{}' not found, using previous",
                pass.index, bind_name
            ));
            if wrote_any {
                if current_is_a {
                    ping_a
                } else {
                    ping_b
                }
            } else {
                base_input
            }
        };

        // resolve output
        let output_target: &GpuTarget = if let Some(ref tname) = output_name {
            targets.get(tname).unwrap()
        } else {
            if current_is_a {
                ping_b
            } else {
                ping_a
            }
        };

        let mut params = serde_json::json!({});
        if let Some(obj) = params.as_object_mut() {
            for (k, v) in &pass.instance_constants {
                obj.insert(k.clone(), v.clone());
            }
            if let Some(constants) = &pass.constants {
                obj.insert("constants".into(), constants.clone());
            }
            if let Some(combos) = &pass.combos {
                obj.insert("combos".into(), combos.clone());
            }
        }
        let eff = EffectPass {
            kind: kind.clone(),
            name: shader.to_string(),
            params,
        };
        let _ = apply_effect_pass(
            device,
            queue,
            bind_layout,
            sampler,
            effect_shader,
            input_target,
            output_target,
            &eff,
        );
        logs.push(format!(
            "plan pass {} executed shader={} bind={} target={:?}",
            pass.index,
            shader,
            if bind_name.is_empty() {
                "<previous>"
            } else {
                &bind_name
            },
            pass.target
        ));

        if output_name.is_none() {
            current_is_a = !current_is_a;
            wrote_any = true;
        } else {
            // named target was written; make it available as latest result by blitting to ping_a
            if let Some(ref tname) = pass.target {
                if let Some(src) = targets.get(tname) {
                    let mut encoder =
                        device.create_command_encoder(&wgpu::CommandEncoderDescriptor {
                            label: Some("plan-blit"),
                        });
                    let pipeline = device.create_render_pipeline(&wgpu::RenderPipelineDescriptor {
                        label: Some("blit"),
                        layout: Some(&device.create_pipeline_layout(
                            &wgpu::PipelineLayoutDescriptor {
                                label: Some("bl"),
                                bind_group_layouts: &[bind_layout],
                                push_constant_ranges: &[],
                            },
                        )),
                        vertex: wgpu::VertexState {
                            module: effect_shader,
                            entry_point: "vs_main",
                            buffers: &[wgpu::VertexBufferLayout {
                                array_stride: std::mem::size_of::<Vertex>() as u64,
                                step_mode: wgpu::VertexStepMode::Vertex,
                                attributes: &[
                                    wgpu::VertexAttribute {
                                        offset: 0,
                                        shader_location: 0,
                                        format: wgpu::VertexFormat::Float32x2,
                                    },
                                    wgpu::VertexAttribute {
                                        offset: 8,
                                        shader_location: 1,
                                        format: wgpu::VertexFormat::Float32x2,
                                    },
                                    wgpu::VertexAttribute {
                                        offset: 16,
                                        shader_location: 2,
                                        format: wgpu::VertexFormat::Float32x4,
                                    },
                                ],
                            }],
                            compilation_options: Default::default(),
                        },
                        fragment: Some(wgpu::FragmentState {
                            module: effect_shader,
                            entry_point: "fs_blend",
                            targets: &[Some(wgpu::ColorTargetState {
                                format: wgpu::TextureFormat::Rgba8UnormSrgb,
                                blend: Some(wgpu::BlendState::REPLACE),
                                write_mask: wgpu::ColorWrites::ALL,
                            })],
                            compilation_options: Default::default(),
                        }),
                        primitive: wgpu::PrimitiveState::default(),
                        depth_stencil: None,
                        multisample: wgpu::MultisampleState::default(),
                        multiview: None,
                        cache: None,
                    });
                    draw_textured_quad(
                        device,
                        &mut encoder,
                        &ping_a.view,
                        &pipeline,
                        bind_layout,
                        sampler,
                        &src.view,
                        &full_quad([1.0, 1.0, 1.0, 1.0]),
                        [1.0, 0.0, 0.0, 0.0],
                        wgpu::LoadOp::Clear(wgpu::Color::TRANSPARENT),
                    );
                    queue.submit(Some(encoder.finish()));
                    current_is_a = true;
                    wrote_any = true;
                }
            }
        }
    }

    // normalize result to ping_a if needed
    if wrote_any && !current_is_a {
        let mut encoder = device.create_command_encoder(&wgpu::CommandEncoderDescriptor {
            label: Some("plan-blit2"),
        });
        let pipeline = device.create_render_pipeline(&wgpu::RenderPipelineDescriptor {
            label: Some("blit2"),
            layout: Some(
                &device.create_pipeline_layout(&wgpu::PipelineLayoutDescriptor {
                    label: Some("bl2"),
                    bind_group_layouts: &[bind_layout],
                    push_constant_ranges: &[],
                }),
            ),
            vertex: wgpu::VertexState {
                module: effect_shader,
                entry_point: "vs_main",
                buffers: &[wgpu::VertexBufferLayout {
                    array_stride: std::mem::size_of::<Vertex>() as u64,
                    step_mode: wgpu::VertexStepMode::Vertex,
                    attributes: &[
                        wgpu::VertexAttribute {
                            offset: 0,
                            shader_location: 0,
                            format: wgpu::VertexFormat::Float32x2,
                        },
                        wgpu::VertexAttribute {
                            offset: 8,
                            shader_location: 1,
                            format: wgpu::VertexFormat::Float32x2,
                        },
                        wgpu::VertexAttribute {
                            offset: 16,
                            shader_location: 2,
                            format: wgpu::VertexFormat::Float32x4,
                        },
                    ],
                }],
                compilation_options: Default::default(),
            },
            fragment: Some(wgpu::FragmentState {
                module: effect_shader,
                entry_point: "fs_blend",
                targets: &[Some(wgpu::ColorTargetState {
                    format: wgpu::TextureFormat::Rgba8UnormSrgb,
                    blend: Some(wgpu::BlendState::REPLACE),
                    write_mask: wgpu::ColorWrites::ALL,
                })],
                compilation_options: Default::default(),
            }),
            primitive: wgpu::PrimitiveState::default(),
            depth_stencil: None,
            multisample: wgpu::MultisampleState::default(),
            multiview: None,
            cache: None,
        });
        draw_textured_quad(
            device,
            &mut encoder,
            &ping_a.view,
            &pipeline,
            bind_layout,
            sampler,
            &ping_b.view,
            &full_quad([1.0, 1.0, 1.0, 1.0]),
            [1.0, 0.0, 0.0, 0.0],
            wgpu::LoadOp::Clear(wgpu::Color::TRANSPARENT),
        );
        queue.submit(Some(encoder.finish()));
    }

    let _ = layer_name;
    (wrote_any, logs)
}

fn apply_effect_pass(
    device: &wgpu::Device,
    queue: &wgpu::Queue,
    bind_layout: &wgpu::BindGroupLayout,
    sampler: &wgpu::Sampler,
    effect_shader: &wgpu::ShaderModule,
    input: &GpuTarget,
    output: &GpuTarget,
    effect: &EffectPass,
) -> EffectExecReport {
    let (uniforms, blend_name) = match effect.kind {
        EffectKind::Opacity => {
            let opacity =
                f32_param(&effect.params, &["opacity", "alpha", "value"], 1.0).clamp(0.0, 1.0);
            ([opacity, 0.0, 0.0, 0.0], "opacity")
        }
        EffectKind::Tint => {
            let c = color_param(
                &effect.params,
                &["color", "tint", "tintcolor"],
                [1.0, 1.0, 1.0],
            );
            let amount = f32_param(
                &effect.params,
                &["amount", "strength", "alpha", "opacity"],
                1.0,
            )
            .clamp(0.0, 1.0);
            ([c[0], c[1], c[2], amount], "tint")
        }
        EffectKind::Blur => {
            let radius = f32_param(&effect.params, &["size", "radius", "blur", "strength"], 2.0)
                .max(0.0)
                .min(32.0);
            (
                [
                    radius / input.width.max(1) as f32,
                    radius / input.height.max(1) as f32,
                    0.0,
                    0.0,
                ],
                "blur",
            )
        }
        EffectKind::Blend => {
            let amount = f32_param(
                &effect.params,
                &["blend", "opacity", "alpha", "amount"],
                1.0,
            )
            .clamp(0.0, 1.0);
            ([amount, 0.0, 0.0, 0.0], "blend")
        }
    };

    let pipeline = device.create_render_pipeline(&wgpu::RenderPipelineDescriptor {
        label: Some("effect-pipeline"),
        layout: Some(
            &device.create_pipeline_layout(&wgpu::PipelineLayoutDescriptor {
                label: Some("epl"),
                bind_group_layouts: &[bind_layout],
                push_constant_ranges: &[],
            }),
        ),
        vertex: wgpu::VertexState {
            module: effect_shader,
            entry_point: "vs_main",
            buffers: &[wgpu::VertexBufferLayout {
                array_stride: std::mem::size_of::<Vertex>() as u64,
                step_mode: wgpu::VertexStepMode::Vertex,
                attributes: &[
                    wgpu::VertexAttribute {
                        offset: 0,
                        shader_location: 0,
                        format: wgpu::VertexFormat::Float32x2,
                    },
                    wgpu::VertexAttribute {
                        offset: 8,
                        shader_location: 1,
                        format: wgpu::VertexFormat::Float32x2,
                    },
                    wgpu::VertexAttribute {
                        offset: 16,
                        shader_location: 2,
                        format: wgpu::VertexFormat::Float32x4,
                    },
                ],
            }],
            compilation_options: Default::default(),
        },
        fragment: Some(wgpu::FragmentState {
            module: effect_shader,
            entry_point: match effect.kind {
                EffectKind::Opacity => "fs_opacity",
                EffectKind::Tint => "fs_tint",
                EffectKind::Blur => "fs_blur",
                EffectKind::Blend => "fs_blend",
            },
            targets: &[Some(wgpu::ColorTargetState {
                format: wgpu::TextureFormat::Rgba8UnormSrgb,
                blend: Some(wgpu::BlendState::REPLACE),
                write_mask: wgpu::ColorWrites::ALL,
            })],
            compilation_options: Default::default(),
        }),
        primitive: wgpu::PrimitiveState::default(),
        depth_stencil: None,
        multisample: wgpu::MultisampleState::default(),
        multiview: None,
        cache: None,
    });

    let mut encoder = device.create_command_encoder(&wgpu::CommandEncoderDescriptor {
        label: Some("effect-enc"),
    });
    draw_textured_quad(
        device,
        &mut encoder,
        &output.view,
        &pipeline,
        bind_layout,
        sampler,
        &input.view,
        &full_quad([1.0, 1.0, 1.0, 1.0]),
        uniforms,
        wgpu::LoadOp::Clear(wgpu::Color::TRANSPARENT),
    );
    queue.submit(Some(encoder.finish()));
    EffectExecReport {
        name: effect.name.clone(),
        executed: true,
        reason: format!("executed {blend_name} pass"),
    }
}

fn render_scene(scene: &mut RenderScene, out_w: u32, out_h: u32) -> Result<Vec<u8>> {
    let instance = wgpu::Instance::new(wgpu::InstanceDescriptor::default());
    let adapter = pollster::block_on(instance.request_adapter(&wgpu::RequestAdapterOptions {
        power_preference: wgpu::PowerPreference::LowPower,
        compatible_surface: None,
        force_fallback_adapter: false,
    }))
    .ok_or_else(|| anyhow!("no suitable GPU adapter (wgpu)"))?;
    let (device, queue) = pollster::block_on(adapter.request_device(
        &wgpu::DeviceDescriptor {
            label: Some("lwe-render"),
            required_features: wgpu::Features::empty(),
            required_limits: wgpu::Limits::default(),
            memory_hints: wgpu::MemoryHints::default(),
        },
        None,
    ))
    .context("request device")?;

    let shader = device.create_shader_module(wgpu::ShaderModuleDescriptor {
        label: Some("shader"),
        source: wgpu::ShaderSource::Wgsl(SHADER.into()),
    });
    let effect_shader = device.create_shader_module(wgpu::ShaderModuleDescriptor {
        label: Some("effect-shader"),
        source: wgpu::ShaderSource::Wgsl(EFFECT_SHADER.into()),
    });
    let bind_layout = device.create_bind_group_layout(&wgpu::BindGroupLayoutDescriptor {
        label: Some("bind"),
        entries: &[
            wgpu::BindGroupLayoutEntry {
                binding: 0,
                visibility: wgpu::ShaderStages::FRAGMENT,
                ty: wgpu::BindingType::Texture {
                    sample_type: wgpu::TextureSampleType::Float { filterable: true },
                    view_dimension: wgpu::TextureViewDimension::D2,
                    multisampled: false,
                },
                count: None,
            },
            wgpu::BindGroupLayoutEntry {
                binding: 1,
                visibility: wgpu::ShaderStages::FRAGMENT,
                ty: wgpu::BindingType::Sampler(wgpu::SamplerBindingType::Filtering),
                count: None,
            },
            wgpu::BindGroupLayoutEntry {
                binding: 2,
                visibility: wgpu::ShaderStages::VERTEX_FRAGMENT,
                ty: wgpu::BindingType::Buffer {
                    ty: wgpu::BufferBindingType::Uniform,
                    has_dynamic_offset: false,
                    min_binding_size: None,
                },
                count: None,
            },
        ],
    });
    let pipeline_layout = device.create_pipeline_layout(&wgpu::PipelineLayoutDescriptor {
        label: Some("pl"),
        bind_group_layouts: &[&bind_layout],
        push_constant_ranges: &[],
    });
    let format = wgpu::TextureFormat::Rgba8UnormSrgb;
    let p_normal = make_pipeline_fmt(
        &device,
        &pipeline_layout,
        &shader,
        format,
        &BlendMode::Normal,
        "p-normal",
    );
    let p_add = make_pipeline_fmt(
        &device,
        &pipeline_layout,
        &shader,
        format,
        &BlendMode::Additive,
        "p-add",
    );
    let p_mul = make_pipeline_fmt(
        &device,
        &pipeline_layout,
        &shader,
        format,
        &BlendMode::Multiply,
        "p-mul",
    );
    let p_screen = make_pipeline_fmt(
        &device,
        &pipeline_layout,
        &shader,
        format,
        &BlendMode::Screen,
        "p-screen",
    );

    let scene_target = make_target(&device, out_w, out_h, "scene-target");
    let layer_a = make_target(&device, out_w, out_h, "layer-a");
    let layer_b = make_target(&device, out_w, out_h, "layer-b");
    let sampler = device.create_sampler(&wgpu::SamplerDescriptor {
        mag_filter: wgpu::FilterMode::Linear,
        min_filter: wgpu::FilterMode::Linear,
        mipmap_filter: wgpu::FilterMode::Linear,
        ..Default::default()
    });

    // clear scene target
    {
        let mut encoder = device.create_command_encoder(&wgpu::CommandEncoderDescriptor {
            label: Some("clear"),
        });
        let _rp = encoder.begin_render_pass(&wgpu::RenderPassDescriptor {
            label: Some("clear-rp"),
            color_attachments: &[Some(wgpu::RenderPassColorAttachment {
                view: &scene_target.view,
                resolve_target: None,
                ops: wgpu::Operations {
                    load: wgpu::LoadOp::Clear(wgpu::Color {
                        r: 0.0,
                        g: 0.0,
                        b: 0.0,
                        a: 1.0,
                    }),
                    store: wgpu::StoreOp::Store,
                },
            })],
            depth_stencil_attachment: None,
            occlusion_query_set: None,
            timestamp_writes: None,
        });
        drop(_rp);
        queue.submit(Some(encoder.finish()));
    }

    let scale = (out_w as f32 / scene.width).min(out_h as f32 / scene.height);
    let draw_w = scene.width * scale;
    let draw_h = scene.height * scale;
    let off_x = (out_w as f32 - draw_w) / 2.0;
    let off_y = (out_h as f32 - draw_h) / 2.0;

    for layer in &mut scene.layers {
        if !layer.visible {
            continue;
        }
        // 1) render layer into layer_a (transparent background)
        let tex = upload_cpu_texture(&device, &queue, &layer.texture, &layer.name);
        let tex_view = tex.create_view(&Default::default());
        let x0 = off_x + layer.x * scale;
        let y0 = off_y + layer.y * scale;
        let x1 = x0 + layer.w * scale;
        let y1 = y0 + layer.h * scale;
        let color = [
            layer.tint[0],
            layer.tint[1],
            layer.tint[2],
            layer.opacity.clamp(0.0, 1.0),
        ];
        let verts = quad_vertices(x0, y0, x1, y1, out_w, out_h, layer.rotation_deg, color);
        let mut encoder = device.create_command_encoder(&wgpu::CommandEncoderDescriptor {
            label: Some("layer-enc"),
        });
        draw_textured_quad(
            &device,
            &mut encoder,
            &layer_a.view,
            &p_normal,
            &bind_layout,
            &sampler,
            &tex_view,
            &verts,
            [1.0, 0.0, 0.0, 0.0],
            wgpu::LoadOp::Clear(wgpu::Color::TRANSPARENT),
        );
        queue.submit(Some(encoder.finish()));

        // 2) effect passes (plan-driven when available, fallback to simple pass queue)
        let mut current_is_a = true;
        let mut used_plan = false;
        if !layer.effect_plans.is_empty() {
            for (pi, plan) in layer.effect_plans.iter().enumerate() {
                let (ok, logs) = execute_effect_plan(
                    &device,
                    &queue,
                    &bind_layout,
                    &sampler,
                    &effect_shader,
                    plan,
                    &layer.name,
                    &layer_a,
                    &layer_a,
                    &layer_b,
                );
                for l in logs {
                    println!(
                        "  plan-exec: layer='{}' effect='{}' {}",
                        layer.name, plan.metadata.original_id, l
                    );
                }
                if ok {
                    used_plan = true;
                    current_is_a = true; /* result normalized to ping_a */
                    // mark reports as executed (best-effort: match by name/id)
                    for r in layer.effect_reports.iter_mut() {
                        let rn = r.name.to_lowercase();
                        if rn.contains(&plan.metadata.original_id)
                            || plan.metadata.original_id.contains(&rn)
                            || rn.is_empty()
                        {
                            r.executed = true;
                            r.reason = "executed via EffectExecutionPlan".into();
                        }
                    }
                    if let Some(r) = layer.effect_reports.get_mut(pi) {
                        r.executed = true;
                        r.reason = "executed via EffectExecutionPlan".into();
                    }
                }
            }
        }
        if !used_plan {
            for (ei, effect) in layer.effects.iter().enumerate() {
                let (input, output) = if current_is_a {
                    (&layer_a, &layer_b)
                } else {
                    (&layer_b, &layer_a)
                };
                let report = apply_effect_pass(
                    &device,
                    &queue,
                    &bind_layout,
                    &sampler,
                    &effect_shader,
                    input,
                    output,
                    effect,
                );
                println!(
                    "  effect-exec: layer='{}' effect='{}' executed={} => {}",
                    layer.name, report.name, report.executed, report.reason
                );
                if let Some(r) = layer.effect_reports.get_mut(ei) {
                    r.executed = report.executed;
                    r.reason = report.reason.clone();
                }
                if matches!(effect.kind, EffectKind::Blur) {
                    let (input2, output2) = if current_is_a {
                        (&layer_b, &layer_a)
                    } else {
                        (&layer_a, &layer_b)
                    };
                    let second = effect.clone();
                    let _report2 = apply_effect_pass(
                        &device,
                        &queue,
                        &bind_layout,
                        &sampler,
                        &effect_shader,
                        input2,
                        output2,
                        &second,
                    );
                    println!(
                        "  effect-exec: layer='{}' effect='{}' => executed blur pass 2",
                        layer.name, effect.name
                    );
                    continue;
                }
                current_is_a = !current_is_a;
            }
        }
        let final_layer_view = if current_is_a {
            &layer_a.view
        } else {
            &layer_b.view
        };

        // 3) composite into scene target
        let comp_pipe = match layer.blend {
            BlendMode::Normal => &p_normal,
            BlendMode::Additive => &p_add,
            BlendMode::Multiply => &p_mul,
            BlendMode::Screen => &p_screen,
        };
        let mut encoder = device.create_command_encoder(&wgpu::CommandEncoderDescriptor {
            label: Some("compose-enc"),
        });
        draw_textured_quad(
            &device,
            &mut encoder,
            &scene_target.view,
            comp_pipe,
            &bind_layout,
            &sampler,
            final_layer_view,
            &full_quad([1.0, 1.0, 1.0, 1.0]),
            [1.0, 0.0, 0.0, 0.0],
            wgpu::LoadOp::Load,
        );
        queue.submit(Some(encoder.finish()));
    }

    let executed_effects: usize = scene
        .layers
        .iter()
        .flat_map(|l| l.effect_reports.iter())
        .filter(|r| r.executed)
        .count();
    let total_effects: usize = scene.layers.iter().map(|l| l.effect_reports.len()).sum();
    if total_effects > 0 {
        println!(
            "effect-summary: executed={}/{} ",
            executed_effects, total_effects
        );
    }

    // readback
    let bytes_per_pixel = 4u32;
    let unpadded_bytes_per_row = out_w * bytes_per_pixel;
    let align = wgpu::COPY_BYTES_PER_ROW_ALIGNMENT;
    let padded_bytes_per_row = ((unpadded_bytes_per_row + align - 1) / align) * align;
    let buffer_size = (padded_bytes_per_row * out_h) as u64;
    let readback = device.create_buffer(&wgpu::BufferDescriptor {
        label: Some("readback"),
        size: buffer_size,
        usage: wgpu::BufferUsages::COPY_DST | wgpu::BufferUsages::MAP_READ,
        mapped_at_creation: false,
    });
    let mut encoder = device.create_command_encoder(&wgpu::CommandEncoderDescriptor {
        label: Some("readback-enc"),
    });
    encoder.copy_texture_to_buffer(
        wgpu::ImageCopyTexture {
            texture: &scene_target.texture,
            mip_level: 0,
            origin: wgpu::Origin3d::ZERO,
            aspect: wgpu::TextureAspect::All,
        },
        wgpu::ImageCopyBuffer {
            buffer: &readback,
            layout: wgpu::ImageDataLayout {
                offset: 0,
                bytes_per_row: Some(padded_bytes_per_row),
                rows_per_image: Some(out_h),
            },
        },
        wgpu::Extent3d {
            width: out_w,
            height: out_h,
            depth_or_array_layers: 1,
        },
    );
    queue.submit(Some(encoder.finish()));
    let slice = readback.slice(..);
    let (tx, rx) = std::sync::mpsc::channel();
    slice.map_async(wgpu::MapMode::Read, move |v| {
        let _ = tx.send(v);
    });
    device.poll(wgpu::Maintain::Wait);
    rx.recv().context("map channel")?.context("map buffer")?;
    let data = slice.get_mapped_range();
    let mut out = vec![0u8; (out_w * out_h * 4) as usize];
    for y in 0..out_h as usize {
        let src = y * padded_bytes_per_row as usize;
        let dst = y * (unpadded_bytes_per_row as usize);
        out[dst..dst + unpadded_bytes_per_row as usize]
            .copy_from_slice(&data[src..src + unpadded_bytes_per_row as usize]);
    }
    drop(data);
    readback.unmap();
    Ok(out)
}

fn save_rgba(path: &Path, w: u32, h: u32, rgba: &[u8]) -> Result<()> {
    let img: RgbaImage =
        ImageBuffer::from_raw(w, h, rgba.to_vec()).ok_or_else(|| anyhow!("image buffer"))?;
    if let Some(parent) = path.parent() {
        fs::create_dir_all(parent)?;
    }
    img.save(path)
        .with_context(|| format!("save {}", path.display()))?;
    Ok(())
}

fn dump_layer_images(scene: &RenderScene, out_w: u32, out_h: u32, base_out: &Path) -> Result<()> {
    let stem = base_out
        .file_stem()
        .and_then(|s| s.to_str())
        .unwrap_or("render");
    let dir = base_out
        .parent()
        .unwrap_or(Path::new("."))
        .join(format!("{stem}.layers"));
    fs::create_dir_all(&dir)?;
    for (i, layer) in scene.layers.iter().enumerate() {
        let single = RenderScene {
            width: scene.width,
            height: scene.height,
            layers: vec![layer.clone()],
            warnings: vec![],
        };
        let mut single = single;
        let rgba = render_scene(&mut single, out_w, out_h)?;
        let name = format!(
            "{:02}_{}_{}.png",
            i,
            sanitize(&layer.kind),
            sanitize(&layer.name)
        );
        save_rgba(&dir.join(name), out_w, out_h, &rgba)?;
    }
    println!("layer dumps: {}", dir.display());
    Ok(())
}

fn sanitize(s: &str) -> String {
    let mut out: String = s
        .chars()
        .map(|c| {
            if c.is_ascii_alphanumeric() || c == '-' || c == '_' {
                c
            } else {
                '_'
            }
        })
        .collect();
    if out.is_empty() {
        out = "layer".into();
    }
    if out.len() > 40 {
        out.truncate(40);
    }
    out
}

fn print_effect_registry_summary() {
    let defs = builtin_effects();
    println!("effect_registry: {} known effects (metadata)", defs.len());
    for d in defs.iter().take(8) {
        println!("  - {} [{}] status={:?}", d.id, d.category, d.status);
    }
}

fn run_batch(args: &[String]) -> Result<()> {
    // args: <workshop-root> --out-dir dir [--limit N]
    let mut root = None;
    let mut out_dir = PathBuf::from("/tmp/opencode/lwe-renders");
    let mut limit: usize = 5;
    let mut i = 0;
    while i < args.len() {
        match args[i].as_str() {
            "--out-dir" => {
                out_dir = PathBuf::from(&args[i + 1]);
                i += 2;
            }
            "--limit" => {
                limit = args[i + 1].parse()?;
                i += 2;
            }
            v if !v.starts_with('-') && root.is_none() => {
                root = Some(PathBuf::from(v));
                i += 1;
            }
            _ => {
                i += 1;
            }
        }
    }
    let root = root.ok_or_else(|| anyhow!("missing workshop root"))?;
    let projects = lwe_core::scan_workshop_root(&root);
    fs::create_dir_all(&out_dir)?;
    let mut rendered = 0usize;
    for sp in projects {
        if rendered >= limit {
            break;
        }
        let Ok(proj) = sp.project else {
            continue;
        };
        if proj.kind_enum() != lwe_core::ProjectKind::Scene {
            continue;
        }
        let Some(src) = proj.resolve_source() else {
            continue;
        };
        if src.extension().and_then(|s| s.to_str()) != Some("pkg") {
            continue;
        }
        let id = sp
            .dir
            .file_name()
            .and_then(|s| s.to_str())
            .unwrap_or("unknown");
        let out = out_dir.join(format!("{id}.png"));
        match (|| -> Result<usize> {
            let (scene_path, _) = resolve_scene(&sp.dir)?;
            let mut scene = load_scene(&scene_path)?;
            let rgba = render_scene(&mut scene, 960, 540)?;
            save_rgba(&out, 960, 540, &rgba)?;
            Ok(scene.layers.len())
        })() {
            Ok(n) => {
                println!("OK  {id} layers={n} -> {}", out.display());
                rendered += 1;
            }
            Err(e) => {
                println!("ERR {id} {e}");
            }
        }
    }
    println!("batch rendered: {rendered}");
    Ok(())
}

fn show_window_image(width: u32, height: u32, rgba: &[u8], title: &str) -> Result<()> {
    use winit::application::ApplicationHandler;
    use winit::event::WindowEvent;
    use winit::event_loop::{ActiveEventLoop, EventLoop};
    use winit::window::{Window, WindowId};

    struct App {
        title: String,
        width: u32,
        height: u32,
        rgba: Vec<u8>,
        window: Option<std::sync::Arc<Window>>,
        surface: Option<wgpu::Surface<'static>>,
        device: Option<wgpu::Device>,
        queue: Option<wgpu::Queue>,
        config: Option<wgpu::SurfaceConfiguration>,
        pipeline: Option<wgpu::RenderPipeline>,
        bind_group: Option<wgpu::BindGroup>,
        vb: Option<wgpu::Buffer>,
    }
    impl ApplicationHandler for App {
        fn resumed(&mut self, event_loop: &ActiveEventLoop) {
            if self.window.is_some() {
                return;
            }
            let attrs = Window::default_attributes()
                .with_title(self.title.clone())
                .with_inner_size(winit::dpi::LogicalSize::new(self.width, self.height));
            let window = std::sync::Arc::new(event_loop.create_window(attrs).unwrap());
            let instance = wgpu::Instance::new(wgpu::InstanceDescriptor::default());
            let surface = instance.create_surface(window.clone()).unwrap();
            let adapter =
                pollster::block_on(instance.request_adapter(&wgpu::RequestAdapterOptions {
                    power_preference: wgpu::PowerPreference::LowPower,
                    compatible_surface: Some(&surface),
                    force_fallback_adapter: false,
                }))
                .unwrap();
            let (device, queue) = pollster::block_on(adapter.request_device(
                &wgpu::DeviceDescriptor {
                    label: Some("lwe-render-window"),
                    required_features: wgpu::Features::empty(),
                    required_limits: wgpu::Limits::default(),
                    memory_hints: wgpu::MemoryHints::default(),
                },
                None,
            ))
            .unwrap();
            let caps = surface.get_capabilities(&adapter);
            let format = caps
                .formats
                .iter()
                .copied()
                .find(|f| f.is_srgb())
                .unwrap_or(caps.formats[0]);
            let config = wgpu::SurfaceConfiguration {
                usage: wgpu::TextureUsages::RENDER_ATTACHMENT,
                format,
                width: self.width,
                height: self.height,
                present_mode: wgpu::PresentMode::Fifo,
                alpha_mode: caps.alpha_modes[0],
                view_formats: vec![],
                desired_maximum_frame_latency: 2,
            };
            surface.configure(&device, &config);
            let shader = device.create_shader_module(wgpu::ShaderModuleDescriptor {
                label: Some("shader"),
                source: wgpu::ShaderSource::Wgsl(SHADER.into()),
            });
            let bind_layout = device.create_bind_group_layout(&wgpu::BindGroupLayoutDescriptor {
                label: Some("bind"),
                entries: &[
                    wgpu::BindGroupLayoutEntry {
                        binding: 0,
                        visibility: wgpu::ShaderStages::FRAGMENT,
                        ty: wgpu::BindingType::Texture {
                            sample_type: wgpu::TextureSampleType::Float { filterable: true },
                            view_dimension: wgpu::TextureViewDimension::D2,
                            multisampled: false,
                        },
                        count: None,
                    },
                    wgpu::BindGroupLayoutEntry {
                        binding: 1,
                        visibility: wgpu::ShaderStages::FRAGMENT,
                        ty: wgpu::BindingType::Sampler(wgpu::SamplerBindingType::Filtering),
                        count: None,
                    },
                    wgpu::BindGroupLayoutEntry {
                        binding: 2,
                        visibility: wgpu::ShaderStages::VERTEX_FRAGMENT,
                        ty: wgpu::BindingType::Buffer {
                            ty: wgpu::BufferBindingType::Uniform,
                            has_dynamic_offset: false,
                            min_binding_size: None,
                        },
                        count: None,
                    },
                ],
            });
            let pipeline_layout = device.create_pipeline_layout(&wgpu::PipelineLayoutDescriptor {
                label: Some("pl"),
                bind_group_layouts: &[&bind_layout],
                push_constant_ranges: &[],
            });
            let pipeline = make_pipeline(
                &device,
                &pipeline_layout,
                &shader,
                format,
                &BlendMode::Normal,
            );
            let sampler = device.create_sampler(&wgpu::SamplerDescriptor {
                mag_filter: wgpu::FilterMode::Linear,
                min_filter: wgpu::FilterMode::Linear,
                mipmap_filter: wgpu::FilterMode::Linear,
                ..Default::default()
            });
            let tex = device.create_texture(&wgpu::TextureDescriptor {
                label: Some("img"),
                size: wgpu::Extent3d {
                    width: self.width,
                    height: self.height,
                    depth_or_array_layers: 1,
                },
                mip_level_count: 1,
                sample_count: 1,
                dimension: wgpu::TextureDimension::D2,
                format: wgpu::TextureFormat::Rgba8UnormSrgb,
                usage: wgpu::TextureUsages::TEXTURE_BINDING | wgpu::TextureUsages::COPY_DST,
                view_formats: &[],
            });
            queue.write_texture(
                wgpu::ImageCopyTexture {
                    texture: &tex,
                    mip_level: 0,
                    origin: wgpu::Origin3d::ZERO,
                    aspect: wgpu::TextureAspect::All,
                },
                &self.rgba,
                wgpu::ImageDataLayout {
                    offset: 0,
                    bytes_per_row: Some(4 * self.width),
                    rows_per_image: Some(self.height),
                },
                wgpu::Extent3d {
                    width: self.width,
                    height: self.height,
                    depth_or_array_layers: 1,
                },
            );
            let view = tex.create_view(&Default::default());
            let uniforms: [f32; 4] = [1.0, 0.0, 0.0, 0.0];
            let ub = device.create_buffer_init(&wgpu::util::BufferInitDescriptor {
                label: Some("ub"),
                contents: bytemuck::cast_slice(&uniforms),
                usage: wgpu::BufferUsages::UNIFORM,
            });
            let bind_group = device.create_bind_group(&wgpu::BindGroupDescriptor {
                label: Some("bg"),
                layout: &bind_layout,
                entries: &[
                    wgpu::BindGroupEntry {
                        binding: 0,
                        resource: wgpu::BindingResource::TextureView(&view),
                    },
                    wgpu::BindGroupEntry {
                        binding: 1,
                        resource: wgpu::BindingResource::Sampler(&sampler),
                    },
                    wgpu::BindGroupEntry {
                        binding: 2,
                        resource: ub.as_entire_binding(),
                    },
                ],
            });
            let verts = [
                Vertex {
                    pos: [-1.0, -1.0],
                    uv: [0.0, 1.0],
                    color: [1.0, 1.0, 1.0, 1.0],
                },
                Vertex {
                    pos: [-1.0, 1.0],
                    uv: [0.0, 0.0],
                    color: [1.0, 1.0, 1.0, 1.0],
                },
                Vertex {
                    pos: [1.0, -1.0],
                    uv: [1.0, 1.0],
                    color: [1.0, 1.0, 1.0, 1.0],
                },
                Vertex {
                    pos: [1.0, -1.0],
                    uv: [1.0, 1.0],
                    color: [1.0, 1.0, 1.0, 1.0],
                },
                Vertex {
                    pos: [-1.0, 1.0],
                    uv: [0.0, 0.0],
                    color: [1.0, 1.0, 1.0, 1.0],
                },
                Vertex {
                    pos: [1.0, 1.0],
                    uv: [1.0, 0.0],
                    color: [1.0, 1.0, 1.0, 1.0],
                },
            ];
            let vb = device.create_buffer_init(&wgpu::util::BufferInitDescriptor {
                label: Some("vb"),
                contents: bytemuck::cast_slice(&verts),
                usage: wgpu::BufferUsages::VERTEX,
            });
            self.window = Some(window);
            self.surface = Some(surface);
            self.device = Some(device);
            self.queue = Some(queue);
            self.config = Some(config);
            self.pipeline = Some(pipeline);
            self.bind_group = Some(bind_group);
            self.vb = Some(vb);
        }
        fn window_event(
            &mut self,
            event_loop: &ActiveEventLoop,
            _id: WindowId,
            event: WindowEvent,
        ) {
            match event {
                WindowEvent::CloseRequested => event_loop.exit(),
                WindowEvent::RedrawRequested => {
                    let (surface, device, queue, config, pipeline, bind_group, vb) = match (
                        &self.surface,
                        &self.device,
                        &self.queue,
                        &self.config,
                        &self.pipeline,
                        &self.bind_group,
                        &self.vb,
                    ) {
                        (Some(a), Some(b), Some(c), Some(d), Some(e), Some(f), Some(g)) => {
                            (a, b, c, d, e, f, g)
                        }
                        _ => return,
                    };
                    let frame = match surface.get_current_texture() {
                        Ok(f) => f,
                        Err(_) => {
                            surface.configure(device, config);
                            return;
                        }
                    };
                    let view = frame.texture.create_view(&Default::default());
                    let mut encoder =
                        device.create_command_encoder(&wgpu::CommandEncoderDescriptor {
                            label: Some("enc"),
                        });
                    {
                        let mut rp = encoder.begin_render_pass(&wgpu::RenderPassDescriptor {
                            label: Some("rp"),
                            color_attachments: &[Some(wgpu::RenderPassColorAttachment {
                                view: &view,
                                resolve_target: None,
                                ops: wgpu::Operations {
                                    load: wgpu::LoadOp::Clear(wgpu::Color::BLACK),
                                    store: wgpu::StoreOp::Store,
                                },
                            })],
                            depth_stencil_attachment: None,
                            occlusion_query_set: None,
                            timestamp_writes: None,
                        });
                        rp.set_pipeline(pipeline);
                        rp.set_bind_group(0, bind_group, &[]);
                        rp.set_vertex_buffer(0, vb.slice(..));
                        rp.draw(0..6, 0..1);
                    }
                    queue.submit(Some(encoder.finish()));
                    frame.present();
                }
                _ => {}
            }
        }
        fn about_to_wait(&mut self, _event_loop: &ActiveEventLoop) {
            if let Some(w) = &self.window {
                w.request_redraw();
            }
        }
    }
    let event_loop = EventLoop::new()?;
    let mut app = App {
        title: title.to_string(),
        width,
        height,
        rgba: rgba.to_vec(),
        window: None,
        surface: None,
        device: None,
        queue: None,
        config: None,
        pipeline: None,
        bind_group: None,
        vb: None,
    };
    event_loop.run_app(&mut app)?;
    Ok(())
}

const EFFECT_SHADER: &str = r#"
struct Uniforms { p0: f32, p1: f32, p2: f32, p3: f32 };
@group(0) @binding(0) var t: texture_2d<f32>;
@group(0) @binding(1) var samp: sampler;
@group(0) @binding(2) var<uniform> u: Uniforms;
struct VsIn { @location(0) pos: vec2<f32>, @location(1) uv: vec2<f32>, @location(2) color: vec4<f32> };
struct VsOut { @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32>, @location(1) color: vec4<f32> };
@vertex fn vs_main(in: VsIn) -> VsOut { var out: VsOut; out.pos = vec4<f32>(in.pos, 0.0, 1.0); out.uv = in.uv; out.color = in.color; return out; }

@fragment fn fs_opacity(in: VsOut) -> @location(0) vec4<f32> {
  let c = textureSample(t, samp, in.uv);
  return vec4<f32>(c.rgb, c.a * clamp(u.p0, 0.0, 1.0));
}
@fragment fn fs_tint(in: VsOut) -> @location(0) vec4<f32> {
  let c = textureSample(t, samp, in.uv);
  let tint = vec3<f32>(u.p0, u.p1, u.p2);
  let amount = clamp(u.p3, 0.0, 1.0);
  let mixed = mix(c.rgb, c.rgb * tint, amount);
  return vec4<f32>(mixed, c.a);
}
@fragment fn fs_blur(in: VsOut) -> @location(0) vec4<f32> {
  let radius = vec2<f32>(u.p0, u.p1);
  var sum = vec4<f32>(0.0);
  var count = 0.0;
  for (var x: i32 = -2; x <= 2; x = x + 1) {
    for (var y: i32 = -2; y <= 2; y = y + 1) {
      let off = vec2<f32>(f32(x), f32(y)) * radius;
      sum = sum + textureSample(t, samp, in.uv + off);
      count = count + 1.0;
    }
  }
  return sum / count;
}
@fragment fn fs_blend(in: VsOut) -> @location(0) vec4<f32> {
  let c = textureSample(t, samp, in.uv);
  let amount = clamp(u.p0, 0.0, 1.0);
  return vec4<f32>(c.rgb, c.a * amount);
}
"#;

const SHADER: &str = r#"
struct Uniforms { opacity: f32, _a:f32, _b:f32, _c:f32 };
@group(0) @binding(0) var t: texture_2d<f32>;
@group(0) @binding(1) var s: sampler;
@group(0) @binding(2) var<uniform> u: Uniforms;

struct VsIn { @location(0) pos: vec2<f32>, @location(1) uv: vec2<f32>, @location(2) color: vec4<f32> };
struct VsOut { @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32>, @location(1) color: vec4<f32> };

@vertex fn vs_main(in: VsIn) -> VsOut {
  var out: VsOut;
  out.pos = vec4<f32>(in.pos, 0.0, 1.0);
  out.uv = in.uv;
  out.color = in.color;
  return out;
}

@fragment fn fs_main(in: VsOut) -> @location(0) vec4<f32> {
  let c = textureSample(t, s, in.uv);
  return vec4<f32>(c.rgb * in.color.rgb, c.a * in.color.a);
}
"#;
