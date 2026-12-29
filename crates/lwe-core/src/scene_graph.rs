use serde::{Deserialize, Serialize};
use serde_json::Value;
use std::collections::BTreeMap;
use std::fs;
use std::path::Path;

/// Full scene document. Unknown top-level fields are preserved.
#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct Scene {
    #[serde(default)]
    pub objects: Vec<SceneObject>,
    #[serde(default)]
    pub general: Option<Value>,
    #[serde(default)]
    pub camera: Option<Value>,
    #[serde(default)]
    pub projection: Option<Value>,
    #[serde(flatten)]
    pub extra: BTreeMap<String, Value>,
}

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct SceneObject {
    #[serde(default)]
    pub id: Option<Value>,
    #[serde(default)]
    pub name: Option<String>,
    #[serde(default)]
    pub image: Option<String>,
    #[serde(default)]
    pub visible: Option<Value>,
    #[serde(default)]
    pub alpha: Option<Value>,
    #[serde(default)]
    pub origin: Option<Value>,
    #[serde(default)]
    pub scale: Option<Value>,
    #[serde(default)]
    pub size: Option<Value>,
    #[serde(default)]
    pub angles: Option<Value>,
    #[serde(default)]
    pub color: Option<Value>,
    #[serde(default)]
    pub effects: Vec<EffectRef>,
    #[serde(default)]
    pub material: Option<String>,
    #[serde(default)]
    pub particle: Option<String>,
    #[serde(default)]
    pub text: Option<Value>,
    #[serde(default)]
    pub sound: Option<Value>,
    #[serde(default)]
    pub properties: Option<Value>,
    #[serde(flatten)]
    pub extra: BTreeMap<String, Value>,
}

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct EffectRef {
    #[serde(default)]
    pub name: Option<String>,
    #[serde(default)]
    pub id: Option<Value>,
    #[serde(default)]
    pub visible: Option<Value>,
    #[serde(default)]
    pub version: Option<String>,
    #[serde(default)]
    pub file: Option<String>,
    #[serde(default)]
    pub passes: Vec<Value>,
    #[serde(default)]
    pub materials: Option<Value>,
    #[serde(flatten)]
    pub extra: BTreeMap<String, Value>,
}

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct UserPropertyDef {
    #[serde(default, rename = "type")]
    pub kind: Option<String>,
    #[serde(default)]
    pub text: Option<String>,
    #[serde(default)]
    pub value: Option<Value>,
    #[serde(default)]
    pub min: Option<Value>,
    #[serde(default)]
    pub max: Option<Value>,
    #[serde(default)]
    pub options: Option<Value>,
    #[serde(default)]
    pub editable: Option<bool>,
    #[serde(flatten)]
    pub extra: BTreeMap<String, Value>,
}

impl Scene {
    pub fn from_json_str(s: &str) -> Result<Self, String> {
        serde_json::from_str(s).map_err(|e| format!("parse scene: {e}"))
    }
    pub fn from_file(path: &Path) -> Result<Self, String> {
        let raw = fs::read_to_string(path).map_err(|e| format!("read {}: {e}", path.display()))?;
        Self::from_json_str(&raw)
    }
}

pub fn vec3_or_vec2(v: &Option<Value>, default: [f32; 3]) -> [f32; 3] {
    let Some(v) = v else {
        return default;
    };
    match v {
        Value::Array(a) => {
            let x = a.get(0).and_then(num_f32).unwrap_or(default[0]);
            let y = a.get(1).and_then(num_f32).unwrap_or(default[1]);
            let z = a.get(2).and_then(num_f32).unwrap_or(default[2]);
            [x, y, z]
        }
        Value::String(s) => {
            let parts: Vec<f32> = s
                .split_whitespace()
                .filter_map(|x| x.parse().ok())
                .collect();
            [
                *parts.get(0).unwrap_or(&default[0]),
                *parts.get(1).unwrap_or(&default[1]),
                *parts.get(2).unwrap_or(&default[2]),
            ]
        }
        _ => default,
    }
}
pub fn vec2(v: &Option<Value>, default: [f32; 2]) -> [f32; 2] {
    let a = vec3_or_vec2(v, [default[0], default[1], 0.0]);
    [a[0], a[1]]
}
fn num_f32(v: &Value) -> Option<f32> {
    v.as_f64()
        .map(|x| x as f32)
        .or_else(|| v.as_i64().map(|x| x as f32))
}

pub fn is_visible(v: &Option<Value>) -> bool {
    match v {
        None => true,
        Some(Value::Bool(b)) => *b,
        Some(Value::Object(m)) => m.get("value").and_then(|v| v.as_bool()).unwrap_or(true),
        Some(Value::String(s)) => s != "false" && s != "0",
        _ => true,
    }
}

pub fn value_f32(v: &Option<Value>, default: f32) -> f32 {
    match v {
        None => default,
        Some(Value::Number(n)) => n.as_f64().unwrap_or(default as f64) as f32,
        Some(Value::String(s)) => s.parse().unwrap_or(default),
        Some(Value::Object(m)) => m.get("value").and_then(num_f32).unwrap_or(default),
        Some(Value::Bool(b)) => {
            if *b {
                1.0
            } else {
                0.0
            }
        }
        _ => default,
    }
}

pub fn object_kind(obj: &SceneObject) -> &'static str {
    let img = obj.image.as_deref().unwrap_or("").to_lowercase();
    if !img.is_empty() {
        if img.contains("util/solidlayer") {
            return "solid";
        }
        if img.contains("util/fullscreenlayer") || img.contains("fullscreenlayer") {
            return "fullscreen";
        }
        if img.contains("util/composelayer") || img.contains("composelayer") {
            return "composite";
        }
        return "image";
    }
    if obj.particle.is_some() {
        return "particle";
    }
    if obj.text.is_some() {
        return "text";
    }
    if obj.sound.is_some() {
        return "sound";
    }
    "unknown"
}
