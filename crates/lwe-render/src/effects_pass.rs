use serde_json::Value;

#[derive(Debug, Clone, PartialEq)]
pub enum EffectKind {
    Opacity,
    Tint,
    Blur,
    Blend,
}

#[derive(Debug, Clone)]
pub struct EffectPass {
    pub kind: EffectKind,
    pub name: String,
    pub params: Value,
}

#[derive(Debug, Clone)]
pub struct EffectExecReport {
    pub name: String,
    pub executed: bool,
    pub reason: String,
}

pub fn parse_effect_pass(name: &str, params: Value) -> Option<EffectPass> {
    let raw = name.trim().replace('\\', "/").to_lowercase();
    // extract candidate tokens: full name, basename, parent dir name
    let mut candidates: Vec<String> = Vec::new();
    candidates.push(raw.clone());
    let path = std::path::Path::new(&raw);
    if let Some(stem) = path.file_stem().and_then(|s| s.to_str()) {
        if stem != "effect" {
            candidates.push(stem.to_string());
        }
    }
    if let Some(parent) = path
        .parent()
        .and_then(|p| p.file_name())
        .and_then(|s| s.to_str())
    {
        candidates.push(parent.to_string());
    }
    // also handle names like "effects/workshop/123/name/effect.json"
    for part in raw.split('/').rev() {
        if part.is_empty() || part == "effect.json" || part == "effects" || part == "workshop" {
            continue;
        }
        if part.chars().all(|c| c.is_ascii_digit()) {
            continue;
        }
        candidates.push(part.to_string());
        break;
    }
    let kind = candidates.iter().find_map(|n| match n.as_str() {
        "opacity" => Some(EffectKind::Opacity),
        "tint" => Some(EffectKind::Tint),
        "blur" | "blurprecise" => Some(EffectKind::Blur),
        "blend" | "blendgradient" => Some(EffectKind::Blend),
        _ => None,
    })?;
    Some(EffectPass {
        kind,
        name: name.to_string(),
        params,
    })
}

pub fn f32_param(params: &Value, keys: &[&str], default: f32) -> f32 {
    for k in keys {
        if let Some(v) = params.get(*k) {
            if let Some(x) = v.as_f64() {
                return x as f32;
            }
            if let Some(x) = v.as_i64() {
                return x as f32;
            }
            if let Some(s) = v.as_str() {
                if let Ok(x) = s.parse::<f32>() {
                    return x;
                }
            }
            if let Some(obj) = v.as_object() {
                if let Some(x) = obj.get("value").and_then(|x| x.as_f64()) {
                    return x as f32;
                }
            }
        }
    }
    // sometimes params are nested under "values" or "constants"
    for container in ["values", "constants", "params"] {
        if let Some(v) = params.get(container) {
            let got = f32_param(v, keys, f32::NAN);
            if got.is_finite() {
                return got;
            }
        }
    }
    default
}

pub fn color_param(params: &Value, keys: &[&str], default: [f32; 3]) -> [f32; 3] {
    for k in keys {
        if let Some(v) = params.get(*k) {
            if let Some(arr) = v.as_array() {
                let r = arr
                    .get(0)
                    .and_then(|x| x.as_f64())
                    .unwrap_or(default[0] as f64) as f32;
                let g = arr
                    .get(1)
                    .and_then(|x| x.as_f64())
                    .unwrap_or(default[1] as f64) as f32;
                let b = arr
                    .get(2)
                    .and_then(|x| x.as_f64())
                    .unwrap_or(default[2] as f64) as f32;
                let norm = |x: f32| if x > 1.0 { x / 255.0 } else { x };
                return [norm(r), norm(g), norm(b)];
            }
            if let Some(obj) = v.as_object() {
                if let Some(v2) = obj.get("value") {
                    return color_param(&serde_json::json!({"k":v2}), &["k"], default);
                }
            }
        }
    }
    for container in ["values", "constants", "params"] {
        if let Some(v) = params.get(container) {
            let c = color_param(v, keys, [f32::NAN; 3]);
            if c[0].is_finite() {
                return c;
            }
        }
    }
    default
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn parses_supported_effects() {
        assert!(matches!(
            parse_effect_pass("opacity", json!({})).unwrap().kind,
            EffectKind::Opacity
        ));
        assert!(matches!(
            parse_effect_pass("Tint", json!({})).unwrap().kind,
            EffectKind::Tint
        ));
        assert!(matches!(
            parse_effect_pass("blur", json!({})).unwrap().kind,
            EffectKind::Blur
        ));
        assert!(matches!(
            parse_effect_pass("blend", json!({})).unwrap().kind,
            EffectKind::Blend
        ));
        assert!(parse_effect_pass("waterwaves", json!({})).is_none());
    }

    #[test]
    fn reads_f32_param_from_nested_value() {
        let p = json!({"values": {"opacity": {"value": 0.5}}});
        assert!((f32_param(&p, &["opacity", "alpha"], 1.0) - 0.5).abs() < 0.001);
    }

    #[test]
    fn reads_color_param() {
        let p = json!({"color": [255, 128, 0]});
        let c = color_param(&p, &["color", "tint"], [1.0, 1.0, 1.0]);
        assert!((c[0] - 1.0).abs() < 0.01);
        assert!((c[1] - 0.501).abs() < 0.02);
        assert!(c[2] < 0.01);
    }

    #[test]
    fn parses_effect_from_we_file_path() {
        assert!(matches!(
            parse_effect_pass("effects/blur/effect.json", json!({}))
                .unwrap()
                .kind,
            EffectKind::Blur
        ));
        assert!(matches!(
            parse_effect_pass(
                "effects/workshop/2978738836/blendgradient/effect.json",
                json!({})
            )
            .unwrap()
            .kind,
            EffectKind::Blend
        ));
        assert!(matches!(
            parse_effect_pass("effects/opacity/effect.json", json!({}))
                .unwrap()
                .kind,
            EffectKind::Opacity
        ));
    }
}
