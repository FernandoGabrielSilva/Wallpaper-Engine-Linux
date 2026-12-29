use serde::Serialize;

#[derive(Debug, Clone, Serialize, PartialEq, Eq)]
#[serde(rename_all = "snake_case")]
pub enum EffectStatus {
    Detected,
    Parsed,
    RenderStub,
    RenderBasic,
    RenderValidated,
}

#[derive(Debug, Clone, Serialize)]
pub struct EffectDefinition {
    pub id: &'static str,
    pub names: &'static [&'static str],
    pub category: &'static str,
    pub status: EffectStatus,
    pub notes: &'static str,
}

pub fn builtin_effects() -> Vec<EffectDefinition> {
    use EffectStatus::*;
    vec![
        EffectDefinition { id: "waterwaves", names: &["waterwaves"], category: "distortion", status: Detected, notes: "Detected in 67 local projects; shader pass not implemented in Rust renderer yet." },
        EffectDefinition { id: "shake", names: &["shake"], category: "motion", status: Detected, notes: "Detected in 60 projects; animation/transform modulation not implemented." },
        EffectDefinition { id: "pulse", names: &["pulse", "pulse_"], category: "color", status: Detected, notes: "Detected in 55+ projects; parameter animation not implemented." },
        EffectDefinition { id: "waterripple", names: &["waterripple"], category: "distortion", status: Detected, notes: "Detected in 44 projects." },
        EffectDefinition { id: "foliagesway", names: &["foliagesway"], category: "motion", status: Detected, notes: "Detected in 36 projects." },
        EffectDefinition { id: "opacity", names: &["opacity"], category: "blend", status: Parsed, notes: "Parameter parsed; global alpha exists, per-effect opacity pass not implemented." },
        EffectDefinition { id: "simple_audio_bars", names: &["Simple_Audio_Bars", "simple_audio_bars"], category: "audio", status: Detected, notes: "Detected in 28 projects; audio spectrum + geometry not implemented." },
        EffectDefinition { id: "godrays", names: &["godrays"], category: "light", status: Detected, notes: "Detected in 28 projects." },
        EffectDefinition { id: "waterflow", names: &["waterflow"], category: "distortion", status: Detected, notes: "Detected in 25 projects." },
        EffectDefinition { id: "blur", names: &["blur", "blurprecise", "blurradial"], category: "blur", status: Detected, notes: "Detected in 23+ projects; multi-pass gaussian/radial blur not implemented." },
        EffectDefinition { id: "tint", names: &["tint"], category: "color", status: Detected, notes: "Detected in 23 projects." },
        EffectDefinition { id: "shine", names: &["shine"], category: "light", status: Detected, notes: "Detected in 22 projects." },
        EffectDefinition { id: "vhs", names: &["vhs"], category: "stylize", status: Detected, notes: "Detected in 17 projects." },
        EffectDefinition { id: "blend", names: &["blend", "blendgradient"], category: "blend", status: Parsed, notes: "Blend mode metadata exists in scene; full blend pass/composite not implemented." },
        EffectDefinition { id: "scroll", names: &["scroll"], category: "motion", status: Detected, notes: "Detected in 14 projects." },
    ]
}

pub fn find_effect(name: &str) -> Option<EffectDefinition> {
    let n = name.to_lowercase();
    builtin_effects().into_iter().find(|e| e.names.iter().any(|x| x.to_lowercase() == n))
}
