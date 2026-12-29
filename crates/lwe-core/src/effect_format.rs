use serde::{Deserialize, Serialize};
use serde_json::Value;
use std::collections::BTreeMap;
use std::fs;
use std::path::{Path, PathBuf};

/// Raw effect definition as found in `effect.json`.
#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct EffectFile {
    #[serde(default)]
    pub name: Option<String>,
    #[serde(default)]
    pub description: Option<String>,
    #[serde(default)]
    pub group: Option<String>,
    #[serde(default)]
    pub version: Option<Value>,
    #[serde(default)]
    pub replacementkey: Option<String>,
    #[serde(default)]
    pub dependencies: Vec<Value>,
    #[serde(default)]
    pub fbos: Vec<FboDef>,
    #[serde(default)]
    pub passes: Vec<EffectPassDef>,
    #[serde(flatten)]
    pub extra: BTreeMap<String, Value>,
}

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct FboDef {
    #[serde(default)]
    pub name: Option<String>,
    #[serde(default)]
    pub scale: Option<Value>,
    #[serde(default)]
    pub format: Option<String>,
    #[serde(flatten)]
    pub extra: BTreeMap<String, Value>,
}

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct EffectPassDef {
    #[serde(default)]
    pub material: Option<String>,
    #[serde(default)]
    pub target: Option<String>,
    #[serde(default)]
    pub bind: Vec<BindDef>,
    #[serde(flatten)]
    pub extra: BTreeMap<String, Value>,
}

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct BindDef {
    #[serde(default)]
    pub name: Option<String>,
    #[serde(default)]
    pub index: Option<Value>,
    #[serde(flatten)]
    pub extra: BTreeMap<String, Value>,
}

/// Material JSON referenced by an effect pass.
#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct MaterialFile {
    #[serde(default)]
    pub name: Option<String>,
    #[serde(default)]
    pub passes: Vec<MaterialPassDef>,
    #[serde(flatten)]
    pub extra: BTreeMap<String, Value>,
}

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct MaterialPassDef {
    #[serde(default)]
    pub shader: Option<String>,
    #[serde(default)]
    pub blending: Option<String>,
    #[serde(default)]
    pub depthtest: Option<String>,
    #[serde(default)]
    pub depthwrite: Option<String>,
    #[serde(default)]
    pub cullmode: Option<String>,
    #[serde(default)]
    pub textures: Option<Value>,
    #[serde(default)]
    pub combos: Option<Value>,
    #[serde(default)]
    pub constants: Option<Value>,
    #[serde(flatten)]
    pub extra: BTreeMap<String, Value>,
}

/// Per-instance effect config from scene.json object.effects[].
#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct EffectInstance {
    #[serde(default)]
    pub id: Option<Value>,
    #[serde(default)]
    pub name: Option<String>,
    #[serde(default)]
    pub file: Option<String>,
    #[serde(default)]
    pub visible: Option<Value>,
    #[serde(default)]
    pub version: Option<String>,
    #[serde(default)]
    pub passes: Vec<EffectInstancePass>,
    #[serde(flatten)]
    pub extra: BTreeMap<String, Value>,
}

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct EffectInstancePass {
    #[serde(default)]
    pub id: Option<Value>,
    #[serde(default)]
    pub constantshadervalues: BTreeMap<String, Value>,
    #[serde(default)]
    pub textures: Option<Value>,
    #[serde(default)]
    pub combos: Option<Value>,
    #[serde(flatten)]
    pub extra: BTreeMap<String, Value>,
}

#[derive(Debug, Clone, Serialize, Default)]
pub struct EffectMetadata {
    pub original_id: String,
    pub display_name: String,
    pub file: String,
    pub group: Option<String>,
    pub version: Option<String>,
    pub replacementkey: Option<String>,
    pub dependency_count: usize,
    pub fbo_count: usize,
    pub pass_count: usize,
}

#[derive(Debug, Clone, Serialize, Default)]
pub struct ResolvedPass {
    pub index: usize,
    pub material: Option<String>,
    pub shader: Option<String>,
    pub blending: Option<String>,
    pub target: Option<String>,
    pub binds: Vec<BindDef>,
    pub combos: Option<Value>,
    pub constants: Option<Value>,
    pub instance_constants: BTreeMap<String, Value>,
    pub textures: Option<Value>,
    pub supported_by_runtime: bool,
    pub unsupported_reason: Option<String>,
}

#[derive(Debug, Clone, Serialize, Default)]
pub struct EffectExecutionPlan {
    pub metadata: EffectMetadata,
    pub fbos: Vec<FboDef>,
    pub passes: Vec<ResolvedPass>,
    pub warnings: Vec<String>,
}

#[derive(Debug, Clone, Serialize, Default)]
pub struct EffectExecutionReport {
    pub original_id: String,
    pub display_name: String,
    pub executed_passes: usize,
    pub total_passes: usize,
    pub supported: bool,
    pub warnings: Vec<String>,
}

impl EffectFile {
    pub fn from_json_str(s: &str) -> Result<Self, String> {
        serde_json::from_str(s).map_err(|e| format!("parse effect.json: {e}"))
    }
    pub fn from_file(path: &Path) -> Result<Self, String> {
        let raw = fs::read_to_string(path).map_err(|e| format!("read {}: {e}", path.display()))?;
        Self::from_json_str(&raw)
    }
}

impl MaterialFile {
    pub fn from_json_str(s: &str) -> Result<Self, String> {
        serde_json::from_str(s).map_err(|e| format!("parse material: {e}"))
    }
}

pub fn normalize_effect_id(file: Option<&str>, name: Option<&str>) -> String {
    let raw = file.unwrap_or("").trim().replace('\\', "/").to_lowercase();
    if !raw.is_empty() {
        let path = Path::new(&raw);
        if let Some(parent) = path
            .parent()
            .and_then(|p| p.file_name())
            .and_then(|s| s.to_str())
        {
            if parent != "effects" && !parent.chars().all(|c| c.is_ascii_digit()) {
                return parent.to_string();
            }
        }
        if let Some(stem) = path.file_stem().and_then(|s| s.to_str()) {
            if stem != "effect" {
                return stem.to_string();
            }
        }
    }
    name.unwrap_or("unknown").trim().to_lowercase()
}

pub fn build_execution_plan(
    effect_file: &EffectFile,
    instance: Option<&EffectInstance>,
    material_lookup: &dyn Fn(&str) -> Option<MaterialFile>,
    runtime_supports_shader: &dyn Fn(&str) -> bool,
) -> EffectExecutionPlan {
    let file = instance.and_then(|i| i.file.as_deref()).unwrap_or("");
    let display_name = instance
        .and_then(|i| i.name.clone())
        .filter(|s| !s.trim().is_empty())
        .or_else(|| effect_file.name.clone())
        .unwrap_or_else(|| file.to_string());
    let metadata = EffectMetadata {
        original_id: normalize_effect_id(
            if file.is_empty() { None } else { Some(file) },
            effect_file.name.as_deref(),
        ),
        display_name,
        file: file.to_string(),
        group: effect_file.group.clone(),
        version: effect_file
            .version
            .as_ref()
            .map(|v| v.to_string().trim_matches('"').to_string()),
        replacementkey: effect_file.replacementkey.clone(),
        dependency_count: effect_file.dependencies.len(),
        fbo_count: effect_file.fbos.len(),
        pass_count: effect_file.passes.len(),
    };

    let mut warnings = Vec::new();
    let mut passes = Vec::new();
    for (i, p) in effect_file.passes.iter().enumerate() {
        let mut shader = None;
        let mut blending = None;
        let mut combos = None;
        let mut constants = None;
        let mut textures = None;
        let mut unsupported_reason = None;

        if let Some(mat_name) = p.material.as_deref() {
            if let Some(mat) = material_lookup(mat_name) {
                if let Some(mp) = mat.passes.first() {
                    shader = mp.shader.clone();
                    blending = mp.blending.clone();
                    combos = mp.combos.clone();
                    constants = mp.constants.clone();
                    textures = mp.textures.clone();
                } else {
                    unsupported_reason = Some("material has no passes".into());
                }
            } else {
                unsupported_reason = Some(format!("material not resolved: {mat_name}"));
                warnings.push(format!("pass {i}: material not resolved: {mat_name}"));
            }
        } else {
            unsupported_reason = Some("pass has no material".into());
        }

        let instance_constants = instance
            .and_then(|inst| inst.passes.get(i))
            .map(|ip| ip.constantshadervalues.clone())
            .unwrap_or_default();
        let instance_textures = instance
            .and_then(|inst| inst.passes.get(i))
            .and_then(|ip| ip.textures.clone());
        if textures.is_none() {
            textures = instance_textures;
        }

        let supported_by_runtime = shader
            .as_deref()
            .map(runtime_supports_shader)
            .unwrap_or(false);
        if !supported_by_runtime {
            if let Some(s) = &shader {
                warnings.push(format!("pass {i}: shader not supported by runtime: {s}"));
            }
        }

        passes.push(ResolvedPass {
            index: i,
            material: p.material.clone(),
            shader,
            blending,
            target: p.target.clone(),
            binds: p.bind.clone(),
            combos,
            constants,
            instance_constants,
            textures,
            supported_by_runtime,
            unsupported_reason,
        });
    }

    EffectExecutionPlan {
        metadata,
        fbos: effect_file.fbos.clone(),
        passes,
        warnings,
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn parses_effect_file_with_fbos_and_binds() {
        let raw = r#"{
          "version": 1,
          "name": "Blur",
          "group": "image",
          "fbos": [{"name":"_rt_QuarterCompoBuffer1","scale":4,"format":"rgba_backbuffer"}],
          "passes": [
            {"material":"materials/effects/blur_downsample4.json","target":"_rt_QuarterCompoBuffer1","bind":[{"name":"previous","index":0}]},
            {"material":"materials/effects/blur_combine.json","bind":[{"name":"_rt_QuarterCompoBuffer1","index":0}]}
          ]
        }"#;
        let eff = EffectFile::from_json_str(raw).expect("parse");
        assert_eq!(eff.name.as_deref(), Some("Blur"));
        assert_eq!(eff.fbos.len(), 1);
        assert_eq!(eff.passes.len(), 2);
        assert_eq!(
            eff.passes[0].target.as_deref(),
            Some("_rt_QuarterCompoBuffer1")
        );
        assert_eq!(eff.passes[0].bind[0].name.as_deref(), Some("previous"));
    }

    #[test]
    fn parses_material_shader_and_combos() {
        let raw = r#"{"passes":[{"shader":"effects/blur_gaussian","blending":"normal","depthtest":"disabled","depthwrite":"disabled","cullmode":"nocull","combos":{"VERTICAL":1}}]}"#;
        let mat = MaterialFile::from_json_str(raw).expect("parse");
        let p = &mat.passes[0];
        assert_eq!(p.shader.as_deref(), Some("effects/blur_gaussian"));
        assert_eq!(p.blending.as_deref(), Some("normal"));
        assert_eq!(
            p.combos
                .as_ref()
                .and_then(|v| v.get("VERTICAL"))
                .and_then(|v| v.as_i64()),
            Some(1)
        );
    }

    #[test]
    fn normalizes_effect_id_from_we_path() {
        assert_eq!(
            normalize_effect_id(Some("effects/blur/effect.json"), Some("Blur")),
            "blur"
        );
        assert_eq!(
            normalize_effect_id(
                Some("effects/workshop/2978738836/blendgradient/effect.json"),
                None
            ),
            "blendgradient"
        );
        assert_eq!(
            normalize_effect_id(None, Some("Custom Name")),
            "custom name"
        );
    }

    #[test]
    fn builds_execution_plan_with_instance_constants() {
        let effect = EffectFile::from_json_str(
            r#"{
          "name":"Water Waves",
          "passes":[{"material":"materials/effects/waterwaves.json"}]
        }"#,
        )
        .unwrap();
        let instance = serde_json::from_value::<EffectInstance>(json!({
          "file":"effects/waterwaves/effect.json",
          "name":"",
          "passes":[{"constantshadervalues":{"direction":1.57,"speed":0.75,"strength":0.15}}]
        }))
        .unwrap();
        let plan = build_execution_plan(
            &effect,
            Some(&instance),
            &|mat| {
                if mat.ends_with("waterwaves.json") {
                    Some(
                        MaterialFile::from_json_str(
                            r#"{"passes":[{"shader":"effects/waterwaves","blending":"normal"}]}"#,
                        )
                        .unwrap(),
                    )
                } else {
                    None
                }
            },
            &|shader| shader == "effects/opacity",
        );
        assert_eq!(plan.metadata.original_id, "waterwaves");
        assert_eq!(plan.passes.len(), 1);
        assert_eq!(plan.passes[0].shader.as_deref(), Some("effects/waterwaves"));
        assert_eq!(
            plan.passes[0]
                .instance_constants
                .get("speed")
                .and_then(|v| v.as_f64()),
            Some(0.75)
        );
        assert!(!plan.passes[0].supported_by_runtime);
        assert!(!plan.warnings.is_empty());
    }
}
