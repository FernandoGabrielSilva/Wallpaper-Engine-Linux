use anyhow::{anyhow, Context, Result};
use bytemuck::{Pod, Zeroable};
use image::{ImageBuffer, Rgba, RgbaImage};
use lwe_core::effects::builtin_effects;
use lwe_core::scene_graph::{is_visible, object_kind, value_f32, vec2, vec3_or_vec2, Scene};
use lwe_core::{decode_tex_file, PkgArchive, WallpaperProject};
use serde_json::Value;
use std::fs;
use std::path::{Path, PathBuf};
use wgpu::util::DeviceExt;

#[repr(C)]
#[derive(Clone, Copy, Pod, Zeroable)]
struct Vertex { pos: [f32; 2], uv: [f32; 2], color: [f32; 4] }

#[derive(Clone)]
struct CpuTexture { width: u32, height: u32, rgba: Vec<u8> }
impl CpuTexture {
    fn white() -> Self { Self { width:1, height:1, rgba: vec![255,255,255,255] } }
    fn solid(r:u8,g:u8,b:u8,a:u8) -> Self { Self { width:1, height:1, rgba: vec![r,g,b,a] } }
}

#[derive(Clone, Debug)]
enum BlendMode { Normal, Additive, Multiply, Screen }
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
    x: f32, y: f32, w: f32, h: f32,
    rotation_deg: f32,
    opacity: f32,
    blend: BlendMode,
    visible: bool,
    tint: [f32; 4],
    diagnostics: Vec<String>,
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
            "--out" => { out_path = PathBuf::from(&args[i+1]); i+=2; }
            "--width" => { width = args[i+1].parse()?; i+=2; }
            "--height" => { height = args[i+1].parse()?; i+=2; }
            "--window" => { show_window = true; i+=1; }
            "--dump-layers" => { dump_layers = true; i+=1; }
            _ => { i+=1; }
        }
    }

    let (scene_path, work_dir) = resolve_scene(&input)?;
    let mut scene = load_scene(&scene_path)?;
    println!("scene: {}", scene_path.display());
    println!("work_dir: {}", work_dir.display());
    println!("scene_size: {}x{}", scene.width, scene.height);
    println!("layers loaded: {}", scene.layers.len());
    for (idx,l) in scene.layers.iter().enumerate() {
        println!(" - [{}] {} kind={} tex={}x{} pos=({:.1},{:.1}) size=({:.1},{:.1}) rot={:.1} opacity={:.2} blend={:?}", idx, l.name, l.kind, l.texture.width, l.texture.height, l.x,l.y,l.w,l.h,l.rotation_deg,l.opacity,l.blend);
        for d in &l.diagnostics { println!("    ! {d}"); }
    }
    for w in &scene.warnings { println!("warning: {w}"); }
    print_effect_registry_summary();

    let rgba = render_scene(&scene, width, height)?;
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
        let cache = std::env::var_os("XDG_CACHE_HOME").map(PathBuf::from)
            .unwrap_or_else(|| std::env::var_os("HOME").map(|h| PathBuf::from(h).join(".cache")).unwrap_or_else(|| PathBuf::from(".cache")));
        let out = cache.join("linux-wallpaper-engine").join("rust-pkg").join(
            input.file_stem().and_then(|s| s.to_str()).unwrap_or("pkg"));
        let _ = fs::remove_dir_all(&out);
        pkg.materialize(&out).map_err(|e| anyhow!(e))?;
        // generic: scene.json, gifscene.json, or first json in root
        for name in ["scene.json", "gifscene.json"] {
            let c = out.join(name);
            if c.exists() { return Ok((c, out)); }
        }
        if let Ok(rd) = fs::read_dir(&out) {
            for e in rd.flatten() {
                let p = e.path();
                if p.extension().and_then(|s| s.to_str()) == Some("json") {
                    if let Some(stem) = p.file_stem().and_then(|s| s.to_str()) {
                        if stem.contains("scene") { return Ok((p, out)); }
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
            if main.exists() { return Ok((main, input.to_path_buf())); }
        }
        let pkg = input.join("scene.pkg");
        if pkg.exists() { return resolve_scene(&pkg); }
        return Err(anyhow!("no scene source in {}", input.display()));
    }
    Err(anyhow!("unsupported input: {}", input.display()))
}

fn load_texture(path: &Path) -> Result<CpuTexture> {
    let ext = path.extension().and_then(|s| s.to_str()).unwrap_or("").to_lowercase();
    if ext == "tex" {
        let img = decode_tex_file(path).map_err(|e| anyhow!(e))?;
        return Ok(CpuTexture { width: img.width, height: img.height, rgba: img.rgba });
    }
    let img = image::open(path).with_context(|| format!("open image {}", path.display()))?.to_rgba8();
    Ok(CpuTexture { width: img.width(), height: img.height(), rgba: img.into_raw() })
}

fn resolve_texture_file(scene_dir: &Path, material_path: &str) -> Option<PathBuf> {
    let mat_path = scene_dir.join(material_path);
    let raw = fs::read_to_string(&mat_path).ok()?;
    let mat: Value = serde_json::from_str(&raw).ok()?;
    let passes = mat.get("passes")?.as_array()?;
    for p in passes {
        let textures = p.get("textures").and_then(|t| t.as_array());
        let Some(textures) = textures else { continue; };
        for t in textures {
            let name = t.as_str().unwrap_or("").trim();
            if name.is_empty() || name == "_rt_FullFrameBuffer" || name == "_rt_ImageLayerComposite" { continue; }
            let base = scene_dir.join("materials").join(name);
            for ext in [".tex", ".png", ".jpg", ".jpeg", ".gif", ".webp"] {
                let c2 = PathBuf::from(format!("{}{}", base.display(), ext));
                if c2.exists() { return Some(c2); }
                let c = base.with_extension(ext.trim_start_matches('.'));
                if c.exists() { return Some(c); }
            }
            let direct = scene_dir.join(name);
            if direct.exists() { return Some(direct); }
            if base.exists() { return Some(base); }
        }
    }
    None
}

fn resolve_object_image(scene_dir: &Path, obj: &lwe_core::SceneObject) -> Option<PathBuf> {
    let image = obj.image.as_deref().unwrap_or("").trim();
    if image.is_empty() { return None; }
    let direct = scene_dir.join(image);
    if !direct.exists() { return None; }
    if direct.extension().and_then(|s| s.to_str()) == Some("json") {
        let raw = fs::read_to_string(&direct).ok()?;
        let model: Value = serde_json::from_str(&raw).ok()?;
        let mat = model.get("material").and_then(|v| v.as_str()).unwrap_or("").trim();
        if mat.is_empty() { return None; }
        return resolve_texture_file(scene_dir, mat);
    }
    Some(direct)
}

fn parse_color(v: &Option<Value>) -> [f32;4] {
    let Some(v) = v else { return [1.0,1.0,1.0,1.0]; };
    match v {
        Value::Array(a) => {
            let r = a.get(0).and_then(|x| x.as_f64()).unwrap_or(1.0) as f32;
            let g = a.get(1).and_then(|x| x.as_f64()).unwrap_or(1.0) as f32;
            let b = a.get(2).and_then(|x| x.as_f64()).unwrap_or(1.0) as f32;
            let a = a.get(3).and_then(|x| x.as_f64()).unwrap_or(1.0) as f32;
            // WE colors are often 0-255 or 0-1
            let norm = |x:f32| if x > 1.0 { x / 255.0 } else { x };
            [norm(r), norm(g), norm(b), if a > 1.0 { a/255.0 } else { a }]
        }
        Value::String(s) => {
            let parts: Vec<f32> = s.split_whitespace().filter_map(|x| x.parse().ok()).collect();
            if parts.len() >= 3 {
                let norm = |x:f32| if x > 1.0 { x/255.0 } else { x };
                return [norm(parts[0]), norm(parts[1]), norm(parts[2]), parts.get(3).copied().map(norm).unwrap_or(1.0)];
            }
            [1.0,1.0,1.0,1.0]
        }
        _ => [1.0,1.0,1.0,1.0]
    }
}

fn load_scene(scene_path: &Path) -> Result<RenderScene> {
    let raw = fs::read_to_string(scene_path).with_context(|| format!("read {}", scene_path.display()))?;
    let scene = Scene::from_json_str(&raw).map_err(|e| anyhow!(e))?;
    let scene_dir = scene_path.parent().unwrap_or(Path::new("."));

    // infer scene size
    let mut scene_w = 1920.0f32;
    let mut scene_h = 1080.0f32;
    for o in &scene.objects {
        let origin = vec2(&o.origin, [0.0,0.0]);
        let scale = vec2(&o.scale, [1.0,1.0]);
        let size = vec2(&o.size, [0.0,0.0]);
        let w = size[0] * scale[0].abs();
        let h = size[1] * scale[1].abs();
        scene_w = scene_w.max(origin[0] + w/2.0);
        scene_h = scene_h.max(origin[1] + h/2.0);
    }
    if (1900.0..=1940.0).contains(&scene_w) { scene_w = 1920.0; }
    if (1060.0..=1100.0).contains(&scene_h) { scene_h = 1080.0; }

    let mut layers = Vec::new();
    let mut warnings = Vec::new();
    for o in &scene.objects {
        let name = o.name.clone().unwrap_or_default();
        if !is_visible(&o.visible) { continue; }
        let kind = object_kind(o).to_string();
        let origin = vec2(&o.origin, [0.0,0.0]);
        let scale = vec2(&o.scale, [1.0,1.0]);
        let mut size = vec2(&o.size, [0.0,0.0]);
        let angles = vec3_or_vec2(&o.angles, [0.0,0.0,0.0]);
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
        if w <= 0.0 || h <= 0.0 { continue; }

        let mut diagnostics = Vec::new();
        if !o.effects.is_empty() {
            diagnostics.push(format!("effects not rendered ({}): {}", o.effects.len(), o.effects.iter().filter_map(|e| e.name.clone().or_else(|| e.file.clone())).collect::<Vec<_>>().join(", ")));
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
                        Err(e) => { diagnostics.push(format!("texture load failed: {e}")); CpuTexture::solid(255,0,255,255) }
                    }
                } else {
                    diagnostics.push("no resolvable image texture".into());
                    continue;
                }
            }
            "solid" => {
                let c = tint;
                CpuTexture::solid((c[0]*255.0) as u8, (c[1]*255.0) as u8, (c[2]*255.0) as u8, 255)
            }
            "fullscreen" | "composite" => {
                // try image/material first, fallback to transparent placeholder
                if let Some(img_path) = resolve_object_image(scene_dir, o) {
                    match load_texture(&img_path) {
                        Ok(t) => t,
                        Err(e) => { diagnostics.push(format!("texture load failed: {e}")); CpuTexture::solid(30,30,30,255) }
                    }
                } else {
                    diagnostics.push(format!("{} layer has no direct image; rendered as placeholder", kind));
                    CpuTexture::solid(20,20,20,255)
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
        let blend = o.extra.get("blend").and_then(|v| v.as_str()).map(BlendMode::parse).unwrap_or(BlendMode::Normal);
        layers.push(RenderLayer { name, kind, texture, x, y, w, h, rotation_deg: angles[2], opacity: alpha.clamp(0.0,1.0), blend, visible:true, tint: [1.0,1.0,1.0,1.0], diagnostics });
    }

    if layers.is_empty() {
        warnings.push("no renderable layers produced (scene may require unsupported effect/util/particle passes)".into());
    }
    // report unsupported object kinds
    let mut unsupported: Vec<String> = scene.objects.iter().map(|o| object_kind(o).to_string()).filter(|k| ["particle","text","sound","unknown"].contains(&k.as_str())).collect();
    unsupported.sort(); unsupported.dedup();
    if !unsupported.is_empty() { warnings.push(format!("unsupported object kinds present: {}", unsupported.join(", "))); }

    Ok(RenderScene { width: scene_w, height: scene_h, layers, warnings })
}

fn blend_state(mode: &BlendMode) -> wgpu::BlendState {
    match mode {
        BlendMode::Normal => wgpu::BlendState::ALPHA_BLENDING,
        BlendMode::Additive => wgpu::BlendState {
            color: wgpu::BlendComponent { src_factor: wgpu::BlendFactor::SrcAlpha, dst_factor: wgpu::BlendFactor::One, operation: wgpu::BlendOperation::Add },
            alpha: wgpu::BlendComponent { src_factor: wgpu::BlendFactor::One, dst_factor: wgpu::BlendFactor::OneMinusSrcAlpha, operation: wgpu::BlendOperation::Add },
        },
        BlendMode::Multiply => wgpu::BlendState {
            color: wgpu::BlendComponent { src_factor: wgpu::BlendFactor::Dst, dst_factor: wgpu::BlendFactor::OneMinusSrcAlpha, operation: wgpu::BlendOperation::Add },
            alpha: wgpu::BlendComponent { src_factor: wgpu::BlendFactor::One, dst_factor: wgpu::BlendFactor::OneMinusSrcAlpha, operation: wgpu::BlendOperation::Add },
        },
        BlendMode::Screen => wgpu::BlendState {
            color: wgpu::BlendComponent { src_factor: wgpu::BlendFactor::One, dst_factor: wgpu::BlendFactor::OneMinusSrc, operation: wgpu::BlendOperation::Add },
            alpha: wgpu::BlendComponent { src_factor: wgpu::BlendFactor::One, dst_factor: wgpu::BlendFactor::OneMinusSrcAlpha, operation: wgpu::BlendOperation::Add },
        },
    }
}

fn make_pipeline(device: &wgpu::Device, layout: &wgpu::PipelineLayout, shader: &wgpu::ShaderModule, format: wgpu::TextureFormat, mode: &BlendMode) -> wgpu::RenderPipeline {
    device.create_render_pipeline(&wgpu::RenderPipelineDescriptor {
        label: Some("pipeline"),
        layout: Some(layout),
        vertex: wgpu::VertexState { module: shader, entry_point: "vs_main", buffers: &[wgpu::VertexBufferLayout { array_stride: std::mem::size_of::<Vertex>() as u64, step_mode: wgpu::VertexStepMode::Vertex, attributes: &[
            wgpu::VertexAttribute{offset:0,shader_location:0,format:wgpu::VertexFormat::Float32x2},
            wgpu::VertexAttribute{offset:8,shader_location:1,format:wgpu::VertexFormat::Float32x2},
            wgpu::VertexAttribute{offset:16,shader_location:2,format:wgpu::VertexFormat::Float32x4},
        ] }], compilation_options: Default::default() },
        fragment: Some(wgpu::FragmentState { module: shader, entry_point: "fs_main", targets: &[Some(wgpu::ColorTargetState { format, blend: Some(blend_state(mode)), write_mask: wgpu::ColorWrites::ALL })], compilation_options: Default::default() }),
        primitive: wgpu::PrimitiveState::default(),
        depth_stencil: None,
        multisample: wgpu::MultisampleState::default(),
        multiview: None,
        cache: None,
    })
}

fn rotate_point(px:f32, py:f32, cx:f32, cy:f32, deg:f32) -> [f32;2] {
    let rad = deg.to_radians();
    let (s,c) = rad.sin_cos();
    let dx = px-cx; let dy = py-cy;
    [cx + dx*c - dy*s, cy + dx*s + dy*c]
}

fn render_scene(scene: &RenderScene, out_w: u32, out_h: u32) -> Result<Vec<u8>> {
    let instance = wgpu::Instance::new(wgpu::InstanceDescriptor::default());
    let adapter = pollster::block_on(instance.request_adapter(&wgpu::RequestAdapterOptions {
        power_preference: wgpu::PowerPreference::LowPower,
        compatible_surface: None,
        force_fallback_adapter: false,
    })).ok_or_else(|| anyhow!("no suitable GPU adapter (wgpu)"))?;
    let (device, queue) = pollster::block_on(adapter.request_device(&wgpu::DeviceDescriptor {
        label: Some("lwe-render"),
        required_features: wgpu::Features::empty(),
        required_limits: wgpu::Limits::default(),
        memory_hints: wgpu::MemoryHints::default(),
    }, None)).context("request device")?;

    let shader = device.create_shader_module(wgpu::ShaderModuleDescriptor { label: Some("shader"), source: wgpu::ShaderSource::Wgsl(SHADER.into()) });
    let bind_layout = device.create_bind_group_layout(&wgpu::BindGroupLayoutDescriptor {
        label: Some("bind"), entries: &[
            wgpu::BindGroupLayoutEntry { binding:0, visibility: wgpu::ShaderStages::FRAGMENT, ty: wgpu::BindingType::Texture { sample_type: wgpu::TextureSampleType::Float { filterable: true }, view_dimension: wgpu::TextureViewDimension::D2, multisampled:false }, count: None },
            wgpu::BindGroupLayoutEntry { binding:1, visibility: wgpu::ShaderStages::FRAGMENT, ty: wgpu::BindingType::Sampler(wgpu::SamplerBindingType::Filtering), count: None },
            wgpu::BindGroupLayoutEntry { binding:2, visibility: wgpu::ShaderStages::VERTEX_FRAGMENT, ty: wgpu::BindingType::Buffer { ty: wgpu::BufferBindingType::Uniform, has_dynamic_offset:false, min_binding_size: None }, count: None },
        ],
    });
    let pipeline_layout = device.create_pipeline_layout(&wgpu::PipelineLayoutDescriptor { label: Some("pl"), bind_group_layouts: &[&bind_layout], push_constant_ranges: &[] });
    let format = wgpu::TextureFormat::Rgba8UnormSrgb;
    let p_normal = make_pipeline(&device, &pipeline_layout, &shader, format, &BlendMode::Normal);
    let p_add = make_pipeline(&device, &pipeline_layout, &shader, format, &BlendMode::Additive);
    let p_mul = make_pipeline(&device, &pipeline_layout, &shader, format, &BlendMode::Multiply);
    let p_screen = make_pipeline(&device, &pipeline_layout, &shader, format, &BlendMode::Screen);

    let target_tex = device.create_texture(&wgpu::TextureDescriptor {
        label: Some("target"), size: wgpu::Extent3d { width: out_w, height: out_h, depth_or_array_layers: 1 },
        mip_level_count: 1, sample_count: 1, dimension: wgpu::TextureDimension::D2,
        format, usage: wgpu::TextureUsages::RENDER_ATTACHMENT | wgpu::TextureUsages::COPY_SRC, view_formats: &[],
    });
    let target_view = target_tex.create_view(&Default::default());
    let sampler = device.create_sampler(&wgpu::SamplerDescriptor { mag_filter: wgpu::FilterMode::Linear, min_filter: wgpu::FilterMode::Linear, mipmap_filter: wgpu::FilterMode::Linear, ..Default::default() });

    let mut encoder = device.create_command_encoder(&wgpu::CommandEncoderDescriptor { label: Some("enc") });
    {
        let mut rp = encoder.begin_render_pass(&wgpu::RenderPassDescriptor {
            label: Some("rp"),
            color_attachments: &[Some(wgpu::RenderPassColorAttachment { view: &target_view, resolve_target: None, ops: wgpu::Operations { load: wgpu::LoadOp::Clear(wgpu::Color { r:0.0,g:0.0,b:0.0,a:1.0 }), store: wgpu::StoreOp::Store } })],
            depth_stencil_attachment: None, occlusion_query_set: None, timestamp_writes: None,
        });

        let scale = (out_w as f32 / scene.width).min(out_h as f32 / scene.height);
        let draw_w = scene.width * scale;
        let draw_h = scene.height * scale;
        let off_x = (out_w as f32 - draw_w) / 2.0;
        let off_y = (out_h as f32 - draw_h) / 2.0;
        let to_ndc = |x:f32,y:f32| -> [f32;2] { [(x / out_w as f32) * 2.0 - 1.0, 1.0 - (y / out_h as f32) * 2.0] };

        for layer in &scene.layers {
            let pipe = match layer.blend {
                BlendMode::Normal => &p_normal,
                BlendMode::Additive => &p_add,
                BlendMode::Multiply => &p_mul,
                BlendMode::Screen => &p_screen,
            };
            rp.set_pipeline(pipe);

            let tex = device.create_texture(&wgpu::TextureDescriptor {
                label: Some(&layer.name), size: wgpu::Extent3d { width: layer.texture.width, height: layer.texture.height, depth_or_array_layers:1 },
                mip_level_count:1, sample_count:1, dimension: wgpu::TextureDimension::D2, format,
                usage: wgpu::TextureUsages::TEXTURE_BINDING | wgpu::TextureUsages::COPY_DST, view_formats:&[],
            });
            queue.write_texture(wgpu::ImageCopyTexture { texture:&tex, mip_level:0, origin: wgpu::Origin3d::ZERO, aspect: wgpu::TextureAspect::All }, &layer.texture.rgba, wgpu::ImageDataLayout { offset:0, bytes_per_row: Some(4*layer.texture.width), rows_per_image: Some(layer.texture.height) }, wgpu::Extent3d { width: layer.texture.width, height: layer.texture.height, depth_or_array_layers:1 });
            let view = tex.create_view(&Default::default());

            let x0 = off_x + layer.x * scale;
            let y0 = off_y + layer.y * scale;
            let x1 = x0 + layer.w * scale;
            let y1 = y0 + layer.h * scale;
            let cx = (x0+x1)/2.0; let cy = (y0+y1)/2.0;
            let p00 = rotate_point(x0,y0,cx,cy,layer.rotation_deg);
            let p10 = rotate_point(x1,y0,cx,cy,layer.rotation_deg);
            let p01 = rotate_point(x0,y1,cx,cy,layer.rotation_deg);
            let p11 = rotate_point(x1,y1,cx,cy,layer.rotation_deg);
            let c = [layer.tint[0], layer.tint[1], layer.tint[2], layer.opacity];
            let verts = [
                Vertex{pos:to_ndc(p00[0],p00[1]), uv:[0.0,0.0], color:c},
                Vertex{pos:to_ndc(p01[0],p01[1]), uv:[0.0,1.0], color:c},
                Vertex{pos:to_ndc(p10[0],p10[1]), uv:[1.0,0.0], color:c},
                Vertex{pos:to_ndc(p10[0],p10[1]), uv:[1.0,0.0], color:c},
                Vertex{pos:to_ndc(p01[0],p01[1]), uv:[0.0,1.0], color:c},
                Vertex{pos:to_ndc(p11[0],p11[1]), uv:[1.0,1.0], color:c},
            ];
            let vb = device.create_buffer_init(&wgpu::util::BufferInitDescriptor { label: Some("vb"), contents: bytemuck::cast_slice(&verts), usage: wgpu::BufferUsages::VERTEX });
            let uniforms: [f32;4] = [layer.opacity, 0.0, 0.0, 0.0];
            let ub = device.create_buffer_init(&wgpu::util::BufferInitDescriptor { label: Some("ub"), contents: bytemuck::cast_slice(&uniforms), usage: wgpu::BufferUsages::UNIFORM });
            let bg = device.create_bind_group(&wgpu::BindGroupDescriptor { label: Some("bg"), layout: &bind_layout, entries: &[
                wgpu::BindGroupEntry { binding:0, resource: wgpu::BindingResource::TextureView(&view) },
                wgpu::BindGroupEntry { binding:1, resource: wgpu::BindingResource::Sampler(&sampler) },
                wgpu::BindGroupEntry { binding:2, resource: ub.as_entire_binding() },
            ]});
            rp.set_bind_group(0, &bg, &[]);
            rp.set_vertex_buffer(0, vb.slice(..));
            rp.draw(0..6, 0..1);
        }
    }

    let bytes_per_pixel = 4u32;
    let unpadded_bytes_per_row = out_w * bytes_per_pixel;
    let align = wgpu::COPY_BYTES_PER_ROW_ALIGNMENT;
    let padded_bytes_per_row = ((unpadded_bytes_per_row + align - 1) / align) * align;
    let buffer_size = (padded_bytes_per_row * out_h) as u64;
    let readback = device.create_buffer(&wgpu::BufferDescriptor { label: Some("readback"), size: buffer_size, usage: wgpu::BufferUsages::COPY_DST | wgpu::BufferUsages::MAP_READ, mapped_at_creation: false });
    encoder.copy_texture_to_buffer(wgpu::ImageCopyTexture { texture: &target_tex, mip_level:0, origin: wgpu::Origin3d::ZERO, aspect: wgpu::TextureAspect::All }, wgpu::ImageCopyBuffer { buffer: &readback, layout: wgpu::ImageDataLayout { offset:0, bytes_per_row: Some(padded_bytes_per_row), rows_per_image: Some(out_h) } }, wgpu::Extent3d { width: out_w, height: out_h, depth_or_array_layers:1 });
    queue.submit(Some(encoder.finish()));
    let slice = readback.slice(..);
    let (tx, rx) = std::sync::mpsc::channel();
    slice.map_async(wgpu::MapMode::Read, move |v| { let _ = tx.send(v); });
    device.poll(wgpu::Maintain::Wait);
    rx.recv().context("map channel")?.context("map buffer")?;
    let data = slice.get_mapped_range();
    let mut out = vec![0u8; (out_w*out_h*4) as usize];
    for y in 0..out_h as usize {
        let src = y * padded_bytes_per_row as usize;
        let dst = y * (unpadded_bytes_per_row as usize);
        out[dst..dst+unpadded_bytes_per_row as usize].copy_from_slice(&data[src..src+unpadded_bytes_per_row as usize]);
    }
    drop(data);
    readback.unmap();
    Ok(out)
}

fn save_rgba(path: &Path, w:u32, h:u32, rgba:&[u8]) -> Result<()> {
    let img: RgbaImage = ImageBuffer::from_raw(w,h,rgba.to_vec()).ok_or_else(|| anyhow!("image buffer"))?;
    if let Some(parent) = path.parent() { fs::create_dir_all(parent)?; }
    img.save(path).with_context(|| format!("save {}", path.display()))?;
    Ok(())
}

fn dump_layer_images(scene: &RenderScene, out_w:u32, out_h:u32, base_out:&Path) -> Result<()> {
    let stem = base_out.file_stem().and_then(|s| s.to_str()).unwrap_or("render");
    let dir = base_out.parent().unwrap_or(Path::new(".")).join(format!("{stem}.layers"));
    fs::create_dir_all(&dir)?;
    for (i, layer) in scene.layers.iter().enumerate() {
        let single = RenderScene { width: scene.width, height: scene.height, layers: vec![layer.clone()], warnings: vec![] };
        let rgba = render_scene(&single, out_w, out_h)?;
        let name = format!("{:02}_{}_{}.png", i, sanitize(&layer.kind), sanitize(&layer.name));
        save_rgba(&dir.join(name), out_w, out_h, &rgba)?;
    }
    println!("layer dumps: {}", dir.display());
    Ok(())
}

fn sanitize(s:&str) -> String {
    let mut out: String = s.chars().map(|c| if c.is_ascii_alphanumeric() || c=='-' || c=='_' { c } else { '_' }).collect();
    if out.is_empty() { out = "layer".into(); }
    if out.len() > 40 { out.truncate(40); }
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
            "--out-dir" => { out_dir = PathBuf::from(&args[i+1]); i+=2; }
            "--limit" => { limit = args[i+1].parse()?; i+=2; }
            v if !v.starts_with('-') && root.is_none() => { root = Some(PathBuf::from(v)); i+=1; }
            _ => { i+=1; }
        }
    }
    let root = root.ok_or_else(|| anyhow!("missing workshop root"))?;
    let projects = lwe_core::scan_workshop_root(&root);
    fs::create_dir_all(&out_dir)?;
    let mut rendered = 0usize;
    for sp in projects {
        if rendered >= limit { break; }
        let Ok(proj) = sp.project else { continue; };
        if proj.kind_enum() != lwe_core::ProjectKind::Scene { continue; }
        let Some(src) = proj.resolve_source() else { continue; };
        if src.extension().and_then(|s| s.to_str()) != Some("pkg") { continue; }
        let id = sp.dir.file_name().and_then(|s| s.to_str()).unwrap_or("unknown");
        let out = out_dir.join(format!("{id}.png"));
        match (|| -> Result<usize> {
            let (scene_path, _) = resolve_scene(&sp.dir)?;
            let scene = load_scene(&scene_path)?;
            let rgba = render_scene(&scene, 960, 540)?;
            save_rgba(&out, 960, 540, &rgba)?;
            Ok(scene.layers.len())
        })() {
            Ok(n) => { println!("OK  {id} layers={n} -> {}", out.display()); rendered += 1; }
            Err(e) => { println!("ERR {id} {e}"); }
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
        title: String, width: u32, height: u32, rgba: Vec<u8>,
        window: Option<std::sync::Arc<Window>>, surface: Option<wgpu::Surface<'static>>,
        device: Option<wgpu::Device>, queue: Option<wgpu::Queue>, config: Option<wgpu::SurfaceConfiguration>,
        pipeline: Option<wgpu::RenderPipeline>, bind_group: Option<wgpu::BindGroup>, vb: Option<wgpu::Buffer>,
    }
    impl ApplicationHandler for App {
        fn resumed(&mut self, event_loop: &ActiveEventLoop) {
            if self.window.is_some() { return; }
            let attrs = Window::default_attributes().with_title(self.title.clone()).with_inner_size(winit::dpi::LogicalSize::new(self.width, self.height));
            let window = std::sync::Arc::new(event_loop.create_window(attrs).unwrap());
            let instance = wgpu::Instance::new(wgpu::InstanceDescriptor::default());
            let surface = instance.create_surface(window.clone()).unwrap();
            let adapter = pollster::block_on(instance.request_adapter(&wgpu::RequestAdapterOptions { power_preference: wgpu::PowerPreference::LowPower, compatible_surface: Some(&surface), force_fallback_adapter:false })).unwrap();
            let (device, queue) = pollster::block_on(adapter.request_device(&wgpu::DeviceDescriptor { label: Some("lwe-render-window"), required_features: wgpu::Features::empty(), required_limits: wgpu::Limits::default(), memory_hints: wgpu::MemoryHints::default() }, None)).unwrap();
            let caps = surface.get_capabilities(&adapter);
            let format = caps.formats.iter().copied().find(|f| f.is_srgb()).unwrap_or(caps.formats[0]);
            let config = wgpu::SurfaceConfiguration { usage: wgpu::TextureUsages::RENDER_ATTACHMENT, format, width: self.width, height: self.height, present_mode: wgpu::PresentMode::Fifo, alpha_mode: caps.alpha_modes[0], view_formats: vec![], desired_maximum_frame_latency: 2 };
            surface.configure(&device, &config);
            let shader = device.create_shader_module(wgpu::ShaderModuleDescriptor { label: Some("shader"), source: wgpu::ShaderSource::Wgsl(SHADER.into()) });
            let bind_layout = device.create_bind_group_layout(&wgpu::BindGroupLayoutDescriptor { label: Some("bind"), entries: &[
                wgpu::BindGroupLayoutEntry { binding:0, visibility: wgpu::ShaderStages::FRAGMENT, ty: wgpu::BindingType::Texture { sample_type: wgpu::TextureSampleType::Float { filterable: true }, view_dimension: wgpu::TextureViewDimension::D2, multisampled:false }, count: None },
                wgpu::BindGroupLayoutEntry { binding:1, visibility: wgpu::ShaderStages::FRAGMENT, ty: wgpu::BindingType::Sampler(wgpu::SamplerBindingType::Filtering), count: None },
                wgpu::BindGroupLayoutEntry { binding:2, visibility: wgpu::ShaderStages::VERTEX_FRAGMENT, ty: wgpu::BindingType::Buffer { ty: wgpu::BufferBindingType::Uniform, has_dynamic_offset:false, min_binding_size: None }, count: None },
            ]});
            let pipeline_layout = device.create_pipeline_layout(&wgpu::PipelineLayoutDescriptor { label: Some("pl"), bind_group_layouts: &[&bind_layout], push_constant_ranges: &[] });
            let pipeline = make_pipeline(&device, &pipeline_layout, &shader, format, &BlendMode::Normal);
            let sampler = device.create_sampler(&wgpu::SamplerDescriptor { mag_filter: wgpu::FilterMode::Linear, min_filter: wgpu::FilterMode::Linear, mipmap_filter: wgpu::FilterMode::Linear, ..Default::default() });
            let tex = device.create_texture(&wgpu::TextureDescriptor { label: Some("img"), size: wgpu::Extent3d { width: self.width, height: self.height, depth_or_array_layers:1 }, mip_level_count:1, sample_count:1, dimension: wgpu::TextureDimension::D2, format: wgpu::TextureFormat::Rgba8UnormSrgb, usage: wgpu::TextureUsages::TEXTURE_BINDING | wgpu::TextureUsages::COPY_DST, view_formats:&[] });
            queue.write_texture(wgpu::ImageCopyTexture { texture:&tex, mip_level:0, origin: wgpu::Origin3d::ZERO, aspect: wgpu::TextureAspect::All }, &self.rgba, wgpu::ImageDataLayout { offset:0, bytes_per_row: Some(4*self.width), rows_per_image: Some(self.height) }, wgpu::Extent3d { width:self.width, height:self.height, depth_or_array_layers:1 });
            let view = tex.create_view(&Default::default());
            let uniforms: [f32;4] = [1.0,0.0,0.0,0.0];
            let ub = device.create_buffer_init(&wgpu::util::BufferInitDescriptor { label: Some("ub"), contents: bytemuck::cast_slice(&uniforms), usage: wgpu::BufferUsages::UNIFORM });
            let bind_group = device.create_bind_group(&wgpu::BindGroupDescriptor { label: Some("bg"), layout: &bind_layout, entries: &[wgpu::BindGroupEntry{binding:0,resource:wgpu::BindingResource::TextureView(&view)}, wgpu::BindGroupEntry{binding:1,resource:wgpu::BindingResource::Sampler(&sampler)}, wgpu::BindGroupEntry{binding:2,resource:ub.as_entire_binding()}] });
            let verts = [
                Vertex{pos:[-1.0,-1.0],uv:[0.0,1.0],color:[1.0,1.0,1.0,1.0]}, Vertex{pos:[-1.0,1.0],uv:[0.0,0.0],color:[1.0,1.0,1.0,1.0]}, Vertex{pos:[1.0,-1.0],uv:[1.0,1.0],color:[1.0,1.0,1.0,1.0]},
                Vertex{pos:[1.0,-1.0],uv:[1.0,1.0],color:[1.0,1.0,1.0,1.0]}, Vertex{pos:[-1.0,1.0],uv:[0.0,0.0],color:[1.0,1.0,1.0,1.0]}, Vertex{pos:[1.0,1.0],uv:[1.0,0.0],color:[1.0,1.0,1.0,1.0]},
            ];
            let vb = device.create_buffer_init(&wgpu::util::BufferInitDescriptor { label: Some("vb"), contents: bytemuck::cast_slice(&verts), usage: wgpu::BufferUsages::VERTEX });
            self.window = Some(window); self.surface = Some(surface); self.device = Some(device); self.queue = Some(queue); self.config = Some(config); self.pipeline = Some(pipeline); self.bind_group = Some(bind_group); self.vb = Some(vb);
        }
        fn window_event(&mut self, event_loop: &ActiveEventLoop, _id: WindowId, event: WindowEvent) {
            match event {
                WindowEvent::CloseRequested => event_loop.exit(),
                WindowEvent::RedrawRequested => {
                    let (surface, device, queue, config, pipeline, bind_group, vb) = match (&self.surface,&self.device,&self.queue,&self.config,&self.pipeline,&self.bind_group,&self.vb) { (Some(a),Some(b),Some(c),Some(d),Some(e),Some(f),Some(g)) => (a,b,c,d,e,f,g), _ => return };
                    let frame = match surface.get_current_texture() { Ok(f) => f, Err(_) => { surface.configure(device, config); return; } };
                    let view = frame.texture.create_view(&Default::default());
                    let mut encoder = device.create_command_encoder(&wgpu::CommandEncoderDescriptor { label: Some("enc") });
                    { let mut rp = encoder.begin_render_pass(&wgpu::RenderPassDescriptor { label: Some("rp"), color_attachments: &[Some(wgpu::RenderPassColorAttachment { view:&view, resolve_target:None, ops: wgpu::Operations { load: wgpu::LoadOp::Clear(wgpu::Color::BLACK), store: wgpu::StoreOp::Store } })], depth_stencil_attachment: None, occlusion_query_set: None, timestamp_writes: None });
                      rp.set_pipeline(pipeline); rp.set_bind_group(0, bind_group, &[]); rp.set_vertex_buffer(0, vb.slice(..)); rp.draw(0..6, 0..1); }
                    queue.submit(Some(encoder.finish()));
                    frame.present();
                }
                _ => {}
            }
        }
        fn about_to_wait(&mut self, _event_loop: &ActiveEventLoop) { if let Some(w) = &self.window { w.request_redraw(); } }
    }
    let event_loop = EventLoop::new()?;
    let mut app = App { title: title.to_string(), width, height, rgba: rgba.to_vec(), window: None, surface: None, device: None, queue: None, config: None, pipeline: None, bind_group: None, vb: None };
    event_loop.run_app(&mut app)?;
    Ok(())
}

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
