use std::fs;
use std::path::Path;

#[derive(Debug, Clone)]
pub struct TexImage {
    pub width: u32,
    pub height: u32,
    pub rgba: Vec<u8>,
}

#[derive(Debug)]
pub struct TexInfo {
    pub width: u32,
    pub height: u32,
    pub format: u32,
    pub container: String,
}

fn read_u32_le(b: &[u8], off: &mut usize) -> Result<u32, String> {
    if *off + 4 > b.len() {
        return Err("truncated tex".into());
    }
    let v = u32::from_le_bytes(b[*off..*off + 4].try_into().unwrap());
    *off += 4;
    Ok(v)
}
fn read_cstr(b: &[u8], off: &mut usize) -> Result<String, String> {
    let start = *off;
    while *off < b.len() && b[*off] != 0 {
        *off += 1;
    }
    if *off >= b.len() {
        return Err("unterminated cstr".into());
    }
    let s = String::from_utf8_lossy(&b[start..*off]).to_string();
    *off += 1;
    Ok(s)
}

fn decode_dxt1(data: &[u8], width: u32, height: u32) -> Vec<u8> {
    let mut out = vec![0u8; (width * height * 4) as usize];
    let bx_n = (width + 3) / 4;
    let by_n = (height + 3) / 4;
    let mut p = 0usize;
    let d565 = |c: u16| -> (u8, u8, u8) {
        let r = (((c >> 11) & 31) * 255 / 31) as u8;
        let g = (((c >> 5) & 63) * 255 / 63) as u8;
        let b = ((c & 31) * 255 / 31) as u8;
        (r, g, b)
    };
    for by in 0..by_n {
        for bx in 0..bx_n {
            if p + 8 > data.len() {
                return out;
            }
            let c0 = u16::from_le_bytes([data[p], data[p + 1]]);
            p += 2;
            let c1 = u16::from_le_bytes([data[p], data[p + 1]]);
            p += 2;
            let table = u32::from_le_bytes([data[p], data[p + 1], data[p + 2], data[p + 3]]);
            p += 4;
            let (r0, g0, b0) = d565(c0);
            let (r1, g1, b1) = d565(c1);
            let mut colors = [
                (r0, g0, b0, 255u8),
                (r1, g1, b1, 255u8),
                (0, 0, 0, 255),
                (0, 0, 0, 255),
            ];
            if c0 > c1 {
                colors[2] = (
                    ((2 * r0 as u16 + r1 as u16) / 3) as u8,
                    ((2 * g0 as u16 + g1 as u16) / 3) as u8,
                    ((2 * b0 as u16 + b1 as u16) / 3) as u8,
                    255,
                );
                colors[3] = (
                    ((r0 as u16 + 2 * r1 as u16) / 3) as u8,
                    ((g0 as u16 + 2 * g1 as u16) / 3) as u8,
                    ((b0 as u16 + 2 * b1 as u16) / 3) as u8,
                    255,
                );
            } else {
                colors[2] = (
                    ((r0 as u16 + r1 as u16) / 2) as u8,
                    ((g0 as u16 + g1 as u16) / 2) as u8,
                    ((b0 as u16 + b1 as u16) / 2) as u8,
                    255,
                );
                colors[3] = (0, 0, 0, 0);
            }
            for py in 0..4u32 {
                for px in 0..4u32 {
                    let idx = ((table >> (2 * (4 * py + px))) & 3) as usize;
                    let x = bx * 4 + px;
                    let y = by * 4 + py;
                    if x < width && y < height {
                        let i = ((y * width + x) * 4) as usize;
                        let c = colors[idx];
                        out[i] = c.0;
                        out[i + 1] = c.1;
                        out[i + 2] = c.2;
                        out[i + 3] = c.3;
                    }
                }
            }
        }
    }
    out
}

fn decode_dxt5(data: &[u8], width: u32, height: u32) -> Vec<u8> {
    let mut out = vec![0u8; (width * height * 4) as usize];
    let bx_n = (width + 3) / 4;
    let by_n = (height + 3) / 4;
    let mut p = 0usize;
    let d565 = |c: u16| -> (u8, u8, u8) {
        let r = (((c >> 11) & 31) * 255 / 31) as u8;
        let g = (((c >> 5) & 63) * 255 / 63) as u8;
        let b = ((c & 31) * 255 / 31) as u8;
        (r, g, b)
    };
    for by in 0..by_n {
        for bx in 0..bx_n {
            if p + 16 > data.len() {
                return out;
            }
            let a0 = data[p];
            let a1 = data[p + 1];
            let mut ab: u64 = 0;
            for i in 0..6 {
                ab |= (data[p + 2 + i] as u64) << (8 * i);
            }
            p += 8;
            let mut alpha = [0u8; 8];
            alpha[0] = a0;
            alpha[1] = a1;
            if a0 > a1 {
                for i in 2..8 {
                    alpha[i] =
                        (((8 - i) as u16 * a0 as u16 + (i - 1) as u16 * a1 as u16) / 7) as u8;
                }
            } else {
                for i in 2..6 {
                    alpha[i] =
                        (((6 - i) as u16 * a0 as u16 + (i - 1) as u16 * a1 as u16) / 5) as u8;
                }
                alpha[6] = 0;
                alpha[7] = 255;
            }
            let c0 = u16::from_le_bytes([data[p], data[p + 1]]);
            p += 2;
            let c1 = u16::from_le_bytes([data[p], data[p + 1]]);
            p += 2;
            let table = u32::from_le_bytes([data[p], data[p + 1], data[p + 2], data[p + 3]]);
            p += 4;
            let (r0, g0, b0) = d565(c0);
            let (r1, g1, b1) = d565(c1);
            let colors = [
                (r0, g0, b0),
                (r1, g1, b1),
                (
                    (((2 * r0 as u16 + r1 as u16) / 3) as u8),
                    (((2 * g0 as u16 + g1 as u16) / 3) as u8),
                    (((2 * b0 as u16 + b1 as u16) / 3) as u8),
                ),
                (
                    (((r0 as u16 + 2 * r1 as u16) / 3) as u8),
                    (((g0 as u16 + 2 * g1 as u16) / 3) as u8),
                    (((b0 as u16 + 2 * b1 as u16) / 3) as u8),
                ),
            ];
            for py in 0..4u32 {
                for px in 0..4u32 {
                    let pix = 4 * py + px;
                    let cidx = ((table >> (2 * pix)) & 3) as usize;
                    let aidx = ((ab >> (3 * pix)) & 7) as usize;
                    let x = bx * 4 + px;
                    let y = by * 4 + py;
                    if x < width && y < height {
                        let i = ((y * width + x) * 4) as usize;
                        let c = colors[cidx];
                        out[i] = c.0;
                        out[i + 1] = c.1;
                        out[i + 2] = c.2;
                        out[i + 3] = alpha[aidx];
                    }
                }
            }
        }
    }
    out
}

fn lz4_decompress(input: &[u8], expected: usize) -> Result<Vec<u8>, String> {
    // Minimal LZ4 block decoder (sufficient for TEX payloads).
    let mut out = Vec::with_capacity(expected);
    let mut i = 0usize;
    while i < input.len() {
        let token = input[i];
        i += 1;
        let mut lit = (token >> 4) as usize;
        if lit == 15 {
            loop {
                if i >= input.len() {
                    return Err("lz4 truncated literal".into());
                }
                let v = input[i];
                i += 1;
                lit += v as usize;
                if v != 255 {
                    break;
                }
            }
        }
        if i + lit > input.len() {
            return Err("lz4 truncated literal data".into());
        }
        out.extend_from_slice(&input[i..i + lit]);
        i += lit;
        if i >= input.len() {
            break;
        }
        if i + 2 > input.len() {
            return Err("lz4 truncated offset".into());
        }
        let offset = u16::from_le_bytes([input[i], input[i + 1]]) as usize;
        i += 2;
        if offset == 0 || offset > out.len() {
            return Err("lz4 invalid offset".into());
        }
        let mut mlen = (token & 0x0F) as usize + 4;
        if (token & 0x0F) == 15 {
            loop {
                if i >= input.len() {
                    return Err("lz4 truncated match".into());
                }
                let v = input[i];
                i += 1;
                mlen += v as usize;
                if v != 255 {
                    break;
                }
            }
        }
        for _ in 0..mlen {
            let b = out[out.len() - offset];
            out.push(b);
        }
    }
    if out.len() != expected {
        return Err(format!("lz4 size mismatch {} != {}", out.len(), expected));
    }
    Ok(out)
}

pub fn decode_tex_bytes(data: &[u8]) -> Result<TexImage, String> {
    if data.len() < 16 {
        return Err("tex too small".into());
    }
    // embedded image
    if let Some(pos) = data.windows(3).position(|w| w == [0xFF, 0xD8, 0xFF]) {
        if let Ok(img) = image::load_from_memory(&data[pos..]) {
            let rgba = img.to_rgba8();
            return Ok(TexImage {
                width: rgba.width(),
                height: rgba.height(),
                rgba: rgba.into_raw(),
            });
        }
    }
    if let Some(pos) = data
        .windows(8)
        .position(|w| w == [0x89, b'P', b'N', b'G', 0x0D, 0x0A, 0x1A, 0x0A])
    {
        if let Ok(img) = image::load_from_memory(&data[pos..]) {
            let rgba = img.to_rgba8();
            return Ok(TexImage {
                width: rgba.width(),
                height: rgba.height(),
                rgba: rgba.into_raw(),
            });
        }
    }

    let mut off = 0usize;
    let magic = read_cstr(data, &mut off)?;
    if !magic.starts_with("TEXV") {
        return Err("not a TEX file".into());
    }

    // TEXI (best-effort; values used for format hints/fallbacks)
    let mut _texi_width = 0u32;
    let mut _texi_height = 0u32;
    let mut format = 0u32;
    if off + 4 <= data.len() && &data[off..off + 4] == b"TEXI" {
        let _texi = read_cstr(data, &mut off)?;
        let _unk = read_u32_le(data, &mut off)?;
        let _flags = read_u32_le(data, &mut off)?;
        _texi_width = read_u32_le(data, &mut off)?;
        _texi_height = read_u32_le(data, &mut off)?;
        let _img_w = read_u32_le(data, &mut off)?;
        let _img_h = read_u32_le(data, &mut off)?;
        format = read_u32_le(data, &mut off)?;
    }

    let texb_pos = data
        .windows(4)
        .position(|w| w == b"TEXB")
        .ok_or("TEXB container not found")?;
    off = texb_pos;
    let texb_magic = read_cstr(data, &mut off)?;

    let parse_legacy =
        |data: &[u8], p0: usize| -> Option<(u32, u32, u32, u32, u32, u32, u32, usize)> {
            let mut p = p0;
            let ic = read_u32_le(data, &mut p).ok()?;
            let _ = read_u32_le(data, &mut p).ok()?;
            let _ = read_u32_le(data, &mut p).ok()?;
            let mc = read_u32_le(data, &mut p).ok()?;
            if mc == 0 || mc > 64 || ic == 0 || ic > 4096 {
                return None;
            }
            let w = read_u32_le(data, &mut p).ok()?;
            let h = read_u32_le(data, &mut p).ok()?;
            let c = read_u32_le(data, &mut p).ok()?;
            let d = read_u32_le(data, &mut p).ok()?;
            let cs = read_u32_le(data, &mut p).ok()?;
            if w == 0 || h == 0 || w > 32768 || h > 32768 {
                return None;
            }
            if p + cs as usize > data.len() {
                return None;
            }
            Some((ic, mc, w, h, c, d, cs, p - 20))
        };
    let parse_v3 = |data: &[u8], p0: usize| -> Option<(u32, u32, u32, u32, u32, u32, u32, usize)> {
        let mut p = p0;
        let ic = read_u32_le(data, &mut p).ok()?;
        let _ = read_u32_le(data, &mut p).ok()?;
        let mc = read_u32_le(data, &mut p).ok()?;
        let w = read_u32_le(data, &mut p).ok()?;
        let h = read_u32_le(data, &mut p).ok()?;
        let c = read_u32_le(data, &mut p).ok()?;
        let d = read_u32_le(data, &mut p).ok()?;
        let cs = read_u32_le(data, &mut p).ok()?;
        if mc == 0 || mc > 64 || ic == 0 || ic > 4096 {
            return None;
        }
        if w == 0 || h == 0 || w > 32768 || h > 32768 {
            return None;
        }
        if p + cs as usize > data.len() {
            return None;
        }
        Some((ic, mc, w, h, c, d, cs, p - 20))
    };
    let parsed = if texb_magic == "TEXB0003" {
        parse_v3(data, off).or_else(|| parse_legacy(data, off))
    } else {
        parse_legacy(data, off).or_else(|| parse_v3(data, off))
    };
    let (_image_count, _mip_count, _w, _h, _c, _d, _cs, mip_hdr_pos) =
        parsed.ok_or("unsupported TEXB layout")?;
    off = mip_hdr_pos;
    let mip_w = read_u32_le(data, &mut off)?;
    let mip_h = read_u32_le(data, &mut off)?;
    let is_compressed = read_u32_le(data, &mut off)?;
    let decomp_size = read_u32_le(data, &mut off)?;
    let comp_size = read_u32_le(data, &mut off)?;

    if off + comp_size as usize > data.len() {
        return Err("truncated TEXB mip data".into());
    }
    let payload = &data[off..off + comp_size as usize];
    let decompressed: Vec<u8> = if is_compressed == 1 {
        lz4_decompress(payload, decomp_size as usize)?
    } else {
        let mut v = payload.to_vec();
        if decomp_size > 0 && v.len() > decomp_size as usize {
            v.truncate(decomp_size as usize);
        }
        v
    };

    let pixel_count = (mip_w as usize) * (mip_h as usize);
    let rgba = if decompressed.len() == pixel_count * 4 {
        decompressed
    } else if decompressed.len() == pixel_count * 2 {
        let mut out = vec![0u8; pixel_count * 4];
        for i in 0..pixel_count {
            out[i * 4] = decompressed[i * 2];
            out[i * 4 + 1] = decompressed[i * 2 + 1];
            out[i * 4 + 2] = 0;
            out[i * 4 + 3] = 255;
        }
        out
    } else if decompressed.len() == pixel_count {
        let mut out = vec![0u8; pixel_count * 4];
        for i in 0..pixel_count {
            let v = decompressed[i];
            out[i * 4] = v;
            out[i * 4 + 1] = v;
            out[i * 4 + 2] = v;
            out[i * 4 + 3] = 255;
        }
        out
    } else if decompressed.len() == (((mip_w + 3) / 4) * ((mip_h + 3) / 4) * 8) as usize {
        decode_dxt1(&decompressed, mip_w, mip_h)
    } else if decompressed.len() == (((mip_w + 3) / 4) * ((mip_h + 3) / 4) * 16) as usize {
        decode_dxt5(&decompressed, mip_w, mip_h)
    } else {
        // try embedded image
        if let Ok(img) = image::load_from_memory(&decompressed) {
            let rgba = img.to_rgba8();
            return Ok(TexImage {
                width: rgba.width(),
                height: rgba.height(),
                rgba: rgba.into_raw(),
            });
        }
        return Err(format!(
            "unsupported TEX pixel format (decompressed={}, {}x{}, format={})",
            decompressed.len(),
            mip_w,
            mip_h,
            format
        ));
    };

    Ok(TexImage {
        width: mip_w,
        height: mip_h,
        rgba,
    })
}

pub fn decode_tex_file(path: &Path) -> Result<TexImage, String> {
    let bytes = fs::read(path).map_err(|e| format!("read {}: {e}", path.display()))?;
    decode_tex_bytes(&bytes)
}
