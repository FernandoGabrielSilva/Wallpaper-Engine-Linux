use serde::Serialize;
use serde_json::Value;
use std::fs;
use std::path::Path;

#[derive(Debug, Clone, Serialize, Default)]
pub struct SceneSummary {
    pub file: String,
    pub object_count: usize,
    pub renderable_image_layers: usize,
    pub effect_layers: usize,
    pub unsupported_reasons: Vec<String>,
    pub sample_objects: Vec<Value>,
}

impl SceneSummary {
    pub fn from_scene_json(path: &Path) -> Result<Self, String> {
        let raw = fs::read_to_string(path).map_err(|e| format!("read {}: {e}", path.display()))?;
        let v: Value =
            serde_json::from_str(&raw).map_err(|e| format!("parse {}: {e}", path.display()))?;
        let objects = v
            .get("objects")
            .and_then(|o| o.as_array())
            .cloned()
            .unwrap_or_default();
        let mut renderable = 0usize;
        let mut effect_layers = 0usize;
        let mut reasons: Vec<String> = Vec::new();
        for o in &objects {
            let image = o.get("image").and_then(|x| x.as_str()).unwrap_or("");
            let has_effects = o
                .get("effects")
                .and_then(|x| x.as_array())
                .map(|a| !a.is_empty())
                .unwrap_or(false);
            let visible = o.get("visible");
            let visible_default = match visible {
                None => true,
                Some(Value::Bool(b)) => *b,
                Some(Value::Object(m)) => m.get("value").and_then(|v| v.as_bool()).unwrap_or(true),
                _ => true,
            };
            if has_effects {
                effect_layers += 1;
            }
            if !image.is_empty() && visible_default {
                renderable += 1;
            }
            if has_effects {
                reasons.push("effects pipeline not fully implemented".into());
            }
            if image.contains("solidlayer")
                || image.contains("composelayer")
                || image.contains("fullscreenlayer")
            {
                reasons.push(
                    "util layer types (solid/compose/fullscreen) not fully implemented".into(),
                );
            }
            if o.get("particle").is_some() || image.is_empty() && o.get("text").is_some() {
                reasons.push("particle/text layers not fully implemented".into());
            }
        }
        reasons.sort();
        reasons.dedup();
        Ok(Self {
            file: path.display().to_string(),
            object_count: objects.len(),
            renderable_image_layers: renderable,
            effect_layers,
            unsupported_reasons: reasons,
            sample_objects: objects.into_iter().take(10).collect(),
        })
    }
}
