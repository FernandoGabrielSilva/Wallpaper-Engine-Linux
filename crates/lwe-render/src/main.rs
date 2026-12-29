use anyhow::{anyhow, Context, Result};
use bytemuck::{Pod, Zeroable};
use image::{ImageBuffer, Rgba};
use lwe_core::{decode_tex_file, PkgArchive, WallpaperProject};
use serde_json::Value;
use std::fs;
use std::path::{Path, PathBuf};
use wgpu::util::DeviceExt;

#[repr(C)]
#[derive(Clone, Copy, Pod, Zeroable)]
struct Vertex {
    pos: [f32; 2],
    uv: [f32; 2],
}

#[derive(Clone)]
struct Layer {
    name: String,
    texture: TexImageCpu,
    x: f32,
    y: f32,
    w: f32,
    h: f32,
    opacity: f32,
    visible: bool,
}

#[derive(Clone)]
struct TexImageCpu {
    width: u32,
    height: u32,
    rgba: Vec<u8>,
}

fn main() -> Result<()> {
    let args = std::env::args().skip(1).collect::<Vec<_>>();
    if args.is_empty() {
        eprintln!("usage: lwe-render <wallpaper-dir-or-pkg> [--out out.png] [--width W] [--height H]");
        std::process::exit(2);
    }
    let input = PathBuf::from(&args[0]);
    let mut out_path = PathBuf::from("bunk-render.png");
    let mut width: u32 = 1920;
    let mut height: u32 = 1080;
    let mut i = 1;
    while i < args.len() {
        match args[i].as_str() {
            "--out" => { out_path = PathBuf::from(&args[i+1]); i+=2; }
            "--width" => { width = args[i+1].parse()?; i+=2; }
            "--height" => { height = args[i+1].parse()?; i+=2; }
            _ => { i+=1; }
        }
    }

    let (scene_path, work_dir) = resolve_scene(&input)?;
    let (layers, scene_w, scene_h) = load_scene_layers(&scene_path)?;
    let width = if width == 0 { scene_w as u32 } else { width };
    let height = if height == 0 { scene_h as u32 } else { height };

    println!("scene: {}", scene_path.display());
    println!("work_dir: {}", work_dir.display());
    println!("layers loaded: {}", layers.len());
    for l in &layers { println!(" - {} ({}x{}) vis={} opacity={}", l.name, l.texture.width, l.texture.height, l.visible, l.opacity); }

    let rgba = render_layers(&layers, scene_w, scene_h, width, height)?;
    let img: ImageBuffer<Rgba<u8>, _> = ImageBuffer::from_raw(width, height, rgba)
        .ok_or_else(|| anyhow!("failed to build image buffer"))?;
    img.save(&out_path).with_context(|| format!("save {}", out_path.display()))?;
    println!("rendered: {}", out_path.display());
    println!("renderer: Rust + wgpu (no C++ renderer)");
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
        return Ok((out.join("scene.json"), out));
    }
    if input.is_dir() {
        let proj = WallpaperProject::load_dir(input).map_err(|e| anyhow!(e))?;
        let main = proj.main_file().ok_or_else(|| anyhow!("no main file"))?;
        if main.extension().and_then(|s| s.to_str()) == Some("pkg") {
            return resolve_scene(&main);
        }
        if main.exists() {
            return Ok((main, input.to_path_buf()));
        }
        let pkg = input.join("scene.pkg");
        if pkg.exists() { return resolve_scene(&pkg); }
        return Err(anyhow!("no scene.json/scene.pkg in {}", input.display()));
    }
    Err(anyhow!("unsupported input: {}", input.display()))
}

fn vec_n(v: &Value, idx: usize, def: f32) -> f32 {
    match v {
        Value::Array(a) => a.get(idx).and_then(|x| x.as_f64()).unwrap_or(def as f64) as f32,
        Value::String(s) => s.split_whitespace().nth(idx).and_then(|x| x.parse::<f32>().ok()).unwrap_or(def),
        _ => def,
    }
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
                let c = base.with_extension(ext.trim_start_matches('.'));
                // with_extension replaces; for names like foo.tex.png avoid confusion
                let c2 = PathBuf::from(format!("{}{}", base.display(), ext));
                if c2.exists() { return Some(c2); }
                if c.exists() { return Some(c); }
            }
            let direct = scene_dir.join(name);
            if direct.exists() { return Some(direct); }
            if base.exists() { return Some(base); }
        }
    }
    None
}

fn resolve_object_image(scene_dir: &Path, obj: &Value) -> Option<PathBuf> {
    let image = obj.get("image").and_then(|v| v.as_str()).unwrap_or("").trim();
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

fn load_texture(path: &Path) -> Result<TexImageCpu> {
    let ext = path.extension().and_then(|s| s.to_str()).unwrap_or("").to_lowercase();
    if ext == "tex" {
        let img = decode_tex_file(path).map_err(|e| anyhow!(e))?;
        return Ok(TexImageCpu { width: img.width, height: img.height, rgba: img.rgba });
    }
    let img = image::open(path).with_context(|| format!("open image {}", path.display()))?.to_rgba8();
    Ok(TexImageCpu { width: img.width(), height: img.height(), rgba: img.into_raw() })
}

fn load_scene_layers(scene_path: &Path) -> Result<(Vec<Layer>, f32, f32)> {
    let raw = fs::read_to_string(scene_path).with_context(|| format!("read {}", scene_path.display()))?;
    let root: Value = serde_json::from_str(&raw).context("parse scene.json")?;
    let scene_dir = scene_path.parent().unwrap_or(Path::new("."));
    let objects = root.get("objects").and_then(|v| v.as_array()).cloned().unwrap_or_default();

    // infer size
    let mut scene_w = 1920.0f32;
    let mut scene_h = 1080.0f32;
    for o in &objects {
        let ox = vec_n(o.get("origin").unwrap_or(&Value::Null), 0, 0.0);
        let oy = vec_n(o.get("origin").unwrap_or(&Value::Null), 1, 0.0);
        let sx = vec_n(o.get("scale").unwrap_or(&Value::Null), 0, 1.0);
        let sy = vec_n(o.get("scale").unwrap_or(&Value::Null), 1, 1.0);
        let w = vec_n(o.get("size").unwrap_or(&Value::Null), 0, 0.0) * sx;
        let h = vec_n(o.get("size").unwrap_or(&Value::Null), 1, 0.0) * sy;
        scene_w = scene_w.max(ox + w / 2.0);
        scene_h = scene_h.max(oy + h / 2.0);
    }
    if (1900.0..=1940.0).contains(&scene_w) { scene_w = 1920.0; }
    if (1060.0..=1100.0).contains(&scene_h) { scene_h = 1080.0; }

    let mut layers = Vec::new();
    for o in &objects {
        let name = o.get("name").and_then(|v| v.as_str()).unwrap_or("").to_string();
        // visible
        let visible = match o.get("visible") {
            None => true,
            Some(Value::Bool(b)) => *b,
            Some(Value::Object(m)) => m.get("value").and_then(|v| v.as_bool()).unwrap_or(true),
            _ => true,
        };
        if !visible { continue; }
        let ox = vec_n(o.get("origin").unwrap_or(&Value::Null), 0, 0.0);
        let oy = vec_n(o.get("origin").unwrap_or(&Value::Null), 1, 0.0);
        let sx = vec_n(o.get("scale").unwrap_or(&Value::Null), 0, 1.0);
        let sy = vec_n(o.get("scale").unwrap_or(&Value::Null), 1, 1.0);
        let w = vec_n(o.get("size").unwrap_or(&Value::Null), 0, 0.0) * sx;
        let h = vec_n(o.get("size").unwrap_or(&Value::Null), 1, 0.0) * sy;
        if w <= 0.0 || h <= 0.0 { continue; }
        let Some(img_path) = resolve_object_image(scene_dir, o) else { continue; };
        let tex = match load_texture(&img_path) {
            Ok(t) => t,
            Err(e) => { eprintln!("warn: tex load failed for {}: {e}", img_path.display()); continue; }
        };
        let opacity = o.get("alpha").and_then(|v| v.as_f64()).unwrap_or(1.0) as f32;
        // WE origin is center, y up. Map to top-left y down.
        let x = ox - w / 2.0;
        let y = (scene_h - oy) - h / 2.0;
        layers.push(Layer { name, texture: tex, x, y, w, h, opacity, visible });
    }
    Ok((layers, scene_w, scene_h))
}

fn render_layers(layers: &[Layer], scene_w: f32, scene_h: f32, out_w: u32, out_h: u32) -> Result<Vec<u8>> {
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

    let shader = device.create_shader_module(wgpu::ShaderModuleDescriptor {
        label: Some("shader"),
        source: wgpu::ShaderSource::Wgsl(SHADER.into()),
    });

    let bind_layout = device.create_bind_group_layout(&wgpu::BindGroupLayoutDescriptor {
        label: Some("bind"),
        entries: &[
            wgpu::BindGroupLayoutEntry { binding:0, visibility: wgpu::ShaderStages::FRAGMENT, ty: wgpu::BindingType::Texture { sample_type: wgpu::TextureSampleType::Float { filterable: true }, view_dimension: wgpu::TextureViewDimension::D2, multisampled:false }, count: None },
            wgpu::BindGroupLayoutEntry { binding:1, visibility: wgpu::ShaderStages::FRAGMENT, ty: wgpu::BindingType::Sampler(wgpu::SamplerBindingType::Filtering), count: None },
            wgpu::BindGroupLayoutEntry { binding:2, visibility: wgpu::ShaderStages::VERTEX_FRAGMENT, ty: wgpu::BindingType::Buffer { ty: wgpu::BufferBindingType::Uniform, has_dynamic_offset:false, min_binding_size: None }, count: None },
        ],
    });
    let pipeline_layout = device.create_pipeline_layout(&wgpu::PipelineLayoutDescriptor { label: Some("pl"), bind_group_layouts: &[&bind_layout], push_constant_ranges: &[] });
    let pipeline = device.create_render_pipeline(&wgpu::RenderPipelineDescriptor {
        label: Some("pipeline"),
        layout: Some(&pipeline_layout),
        vertex: wgpu::VertexState { module: &shader, entry_point: "vs_main", buffers: &[wgpu::VertexBufferLayout { array_stride: std::mem::size_of::<Vertex>() as u64, step_mode: wgpu::VertexStepMode::Vertex, attributes: &[wgpu::VertexAttribute{offset:0,shader_location:0,format:wgpu::VertexFormat::Float32x2}, wgpu::VertexAttribute{offset:8,shader_location:1,format:wgpu::VertexFormat::Float32x2}] }], compilation_options: Default::default() },
        fragment: Some(wgpu::FragmentState { module: &shader, entry_point: "fs_main", targets: &[Some(wgpu::ColorTargetState { format: wgpu::TextureFormat::Rgba8UnormSrgb, blend: Some(wgpu::BlendState::ALPHA_BLENDING), write_mask: wgpu::ColorWrites::ALL })], compilation_options: Default::default() }),
        primitive: wgpu::PrimitiveState::default(),
        depth_stencil: None,
        multisample: wgpu::MultisampleState::default(),
        multiview: None,
        cache: None,
    });

    let target_tex = device.create_texture(&wgpu::TextureDescriptor {
        label: Some("target"), size: wgpu::Extent3d { width: out_w, height: out_h, depth_or_array_layers: 1 },
        mip_level_count: 1, sample_count: 1, dimension: wgpu::TextureDimension::D2,
        format: wgpu::TextureFormat::Rgba8UnormSrgb, usage: wgpu::TextureUsages::RENDER_ATTACHMENT | wgpu::TextureUsages::COPY_SRC, view_formats: &[],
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
        rp.set_pipeline(&pipeline);

        // Scale scene into output keeping aspect (fit)
        let scale = (out_w as f32 / scene_w).min(out_h as f32 / scene_h);
        let draw_w = scene_w * scale;
        let draw_h = scene_h * scale;
        let off_x = (out_w as f32 - draw_w) / 2.0;
        let off_y = (out_h as f32 - draw_h) / 2.0;

        for layer in layers {
            let tex = device.create_texture(&wgpu::TextureDescriptor {
                label: Some(&layer.name), size: wgpu::Extent3d { width: layer.texture.width, height: layer.texture.height, depth_or_array_layers:1 },
                mip_level_count:1, sample_count:1, dimension: wgpu::TextureDimension::D2, format: wgpu::TextureFormat::Rgba8UnormSrgb,
                usage: wgpu::TextureUsages::TEXTURE_BINDING | wgpu::TextureUsages::COPY_DST, view_formats:&[],
            });
            queue.write_texture(wgpu::ImageCopyTexture { texture:&tex, mip_level:0, origin: wgpu::Origin3d::ZERO, aspect: wgpu::TextureAspect::All }, &layer.texture.rgba, wgpu::ImageDataLayout { offset:0, bytes_per_row: Some(4*layer.texture.width), rows_per_image: Some(layer.texture.height) }, wgpu::Extent3d { width: layer.texture.width, height: layer.texture.height, depth_or_array_layers:1 });
            let view = tex.create_view(&Default::default());

            // quad in pixel coords -> NDC
            let x0 = off_x + layer.x * scale;
            let y0 = off_y + layer.y * scale;
            let x1 = x0 + layer.w * scale;
            let y1 = y0 + layer.h * scale;
            let to_ndc = |x:f32,y:f32| -> [f32;2] { [(x / out_w as f32) * 2.0 - 1.0, 1.0 - (y / out_h as f32) * 2.0] };
            let p00 = to_ndc(x0,y0); let p10=to_ndc(x1,y0); let p01=to_ndc(x0,y1); let p11=to_ndc(x1,y1);
            let verts = [
                Vertex{pos:p00,uv:[0.0,0.0]}, Vertex{pos:p01,uv:[0.0,1.0]}, Vertex{pos:p10,uv:[1.0,0.0]},
                Vertex{pos:p10,uv:[1.0,0.0]}, Vertex{pos:p01,uv:[0.0,1.0]}, Vertex{pos:p11,uv:[1.0,1.0]},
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

    // readback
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

const SHADER: &str = r#"
struct Uniforms { opacity: f32, _a:f32, _b:f32, _c:f32 };
@group(0) @binding(0) var t: texture_2d<f32>;
@group(0) @binding(1) var s: sampler;
@group(0) @binding(2) var<uniform> u: Uniforms;

struct VsIn { @location(0) pos: vec2<f32>, @location(1) uv: vec2<f32> };
struct VsOut { @builtin(position) pos: vec4<f32>, @location(0) uv: vec2<f32> };

@vertex fn vs_main(in: VsIn) -> VsOut {
  var out: VsOut;
  out.pos = vec4<f32>(in.pos, 0.0, 1.0);
  out.uv = in.uv;
  return out;
}

@fragment fn fs_main(in: VsOut) -> @location(0) vec4<f32> {
  let c = textureSample(t, s, in.uv);
  return vec4<f32>(c.rgb, c.a * u.opacity);
}
"#;
