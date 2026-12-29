use crate::pkg::PkgArchive;
use crate::project::{ProjectKind, WallpaperProject};
use crate::scan::ScannedProject;
use serde::Serialize;
use std::collections::{BTreeMap, BTreeSet};
use std::path::Path;

#[derive(Debug, Clone, Serialize, Default)]
pub struct ProjectDiagnostic {
    pub id: String,
    pub title: String,
    pub kind: String,
    pub main_file: String,
    pub main_exists: bool,
    pub has_pkg: bool,
    pub pkg_version: Option<String>,
    pub pkg_entries: usize,
    pub detected_resources: Vec<String>,
    pub detected_effects: Vec<String>,
    pub pkg_extensions: Vec<String>,
    pub warnings: Vec<String>,
    pub supported_basic: bool,
}

#[derive(Debug, Clone, Serialize, Default)]
pub struct LibraryDiagnostic {
    pub total_projects: usize,
    pub by_kind: BTreeMap<String, usize>,
    pub pkg_projects: usize,
    pub scene_pkg_projects: usize,
    pub web_projects: usize,
    pub video_projects: usize,
    pub unknown_projects: usize,
    pub top_effects: Vec<(String, usize)>,
    pub top_extensions_in_pkgs: Vec<(String, usize)>,
    pub projects: Vec<ProjectDiagnostic>,
}

fn ext(name: &str) -> String {
    std::path::Path::new(name)
        .extension()
        .and_then(|s| s.to_str())
        .unwrap_or("")
        .to_lowercase()
}

pub fn diagnose_project(proj: &WallpaperProject) -> ProjectDiagnostic {
    let id = proj
        .path
        .file_name()
        .and_then(|s| s.to_str())
        .unwrap_or("")
        .to_string();
    let kind = proj.kind_enum();
    let main = proj
        .main_file()
        .unwrap_or_else(|| proj.path.join("scene.json"));
    let main_exists = main.exists();
    let pkg_path = proj.path.join("scene.pkg");
    let mut d = ProjectDiagnostic {
        id,
        title: proj.title.clone().unwrap_or_default(),
        kind: kind.as_str().to_string(),
        main_file: proj.file.clone().unwrap_or_default(),
        main_exists,
        has_pkg: pkg_path.exists(),
        ..Default::default()
    };

    // detect by actual files
    if pkg_path.exists() {
        match PkgArchive::open(&pkg_path) {
            Ok(pkg) => {
                d.pkg_version = Some(pkg.version.clone());
                d.pkg_entries = pkg.names().len();
                let mut effects = BTreeSet::new();
                let mut resources = BTreeSet::new();
                let mut exts: BTreeSet<String> = BTreeSet::new();
                let mut has_scene = false;
                for name in pkg.names() {
                    let n = name.replace('\\', "/");
                    let e = ext(&n);
                    if !e.is_empty() {
                        exts.insert(e.clone());
                    }
                    let nl = n.to_lowercase();
                    if nl.ends_with("scene.json") {
                        has_scene = true;
                        resources.insert("scene.json".into());
                    }
                    if nl.ends_with(".tex") {
                        resources.insert("texture:tex".into());
                    }
                    if nl.ends_with(".png")
                        || nl.ends_with(".jpg")
                        || nl.ends_with(".jpeg")
                        || nl.ends_with(".gif")
                        || nl.ends_with(".webp")
                    {
                        resources.insert("texture:image".into());
                    }
                    if nl.ends_with(".mp4") || nl.ends_with(".webm") || nl.ends_with(".mov") {
                        resources.insert("video".into());
                    }
                    if nl.ends_with(".mp3")
                        || nl.ends_with(".wav")
                        || nl.ends_with(".ogg")
                        || nl.ends_with(".flac")
                    {
                        resources.insert("audio".into());
                    }
                    if nl.ends_with(".vert")
                        || nl.ends_with(".frag")
                        || nl.ends_with(".glsl")
                        || nl.ends_with(".hlsl")
                    {
                        resources.insert("shader".into());
                    }
                    if nl.starts_with("particles/") || nl.contains("/particle/") {
                        resources.insert("particle".into());
                    }
                    if nl.starts_with("models/") {
                        resources.insert("model".into());
                    }
                    if nl.starts_with("materials/") {
                        resources.insert("material".into());
                    }
                    if nl.ends_with(".js") || nl.ends_with(".ts") {
                        resources.insert("script".into());
                    }
                    if nl.ends_with("/effect.json") || nl == "effect.json" {
                        resources.insert("effect".into());
                        if let Some(parent) = Path::new(&n)
                            .parent()
                            .and_then(|p| p.file_name())
                            .and_then(|s| s.to_str())
                        {
                            if parent != "effects" {
                                effects.insert(parent.to_string());
                            }
                        }
                    }
                }
                if has_scene && !d.main_exists {
                    d.warnings.push(
                        "project.json points to missing main file but scene.json exists inside pkg"
                            .into(),
                    );
                }
                d.detected_resources = resources.into_iter().collect();
                d.detected_effects = effects.into_iter().collect();
                d.pkg_extensions = exts.into_iter().map(|e| format!(".{e}")).collect();
                d.supported_basic = has_scene; // basic: we can at least parse/open
            }
            Err(e) => d.warnings.push(format!("pkg parse error: {e}")),
        }
    } else {
        // non-pkg: check main
        if let Some(file) = proj.main_file() {
            if file.exists() {
                match ext(file.to_string_lossy().as_ref()).as_str() {
                    "mp4" | "webm" | "avi" | "mov" | "mkv" => {
                        d.detected_resources.push("video".into());
                        d.supported_basic = true;
                    }
                    "html" | "htm" => {
                        d.detected_resources.push("web".into());
                        d.supported_basic = true;
                    }
                    "gif" | "png" | "jpg" | "jpeg" | "webp" => {
                        d.detected_resources.push("image".into());
                        d.supported_basic = true;
                    }
                    "json" => {
                        d.detected_resources.push("scene.json".into());
                        d.supported_basic = true;
                    }
                    _ => {
                        d.warnings.push("unknown main file extension".into());
                    }
                }
            } else if proj.file.is_none() {
                d.warnings
                    .push("project has no main file (preset/dependency-only entry?)".into());
            } else {
                d.warnings.push("main file declared but missing".into());
            }
        }
    }

    // kind-specific notes
    match kind {
        ProjectKind::Video => {
            if !d.detected_resources.iter().any(|r| r == "video") {
                d.detected_resources.push("video".into());
            }
            d.supported_basic = true;
        }
        ProjectKind::Web => {
            if !d.detected_resources.iter().any(|r| r == "web") {
                d.detected_resources.push("web".into());
            }
            d.supported_basic = true;
        }
        ProjectKind::Application => {
            d.warnings
                .push("application wallpapers are not safely supported".into());
            d.supported_basic = false;
        }
        ProjectKind::Unknown => {
            d.warnings.push("unknown project type".into());
        }
        ProjectKind::Scene => {}
    }

    d
}

pub fn diagnose_library(projects: &[ScannedProject]) -> LibraryDiagnostic {
    let mut lib = LibraryDiagnostic::default();
    let mut effect_counts: BTreeMap<String, usize> = BTreeMap::new();
    let mut ext_counts: BTreeMap<String, usize> = BTreeMap::new();

    for sp in projects {
        lib.total_projects += 1;
        match &sp.project {
            Ok(proj) => {
                let diag = diagnose_project(proj);
                *lib.by_kind.entry(diag.kind.clone()).or_insert(0) += 1;
                match diag.kind.as_str() {
                    "scene" => { /* counted by kind */ }
                    "video" => lib.video_projects += 1,
                    "web" => lib.web_projects += 1,
                    "unknown" => lib.unknown_projects += 1,
                    _ => {}
                }
                if diag.has_pkg {
                    lib.pkg_projects += 1;
                }
                if diag.kind == "scene" && diag.has_pkg {
                    lib.scene_pkg_projects += 1;
                }
                for e in &diag.detected_effects {
                    *effect_counts.entry(e.clone()).or_insert(0) += 1;
                }
                // collect ext counts by re-reading pkg names? we already have; cheap to skip
                for e in &diag.pkg_extensions {
                    *ext_counts.entry(e.clone()).or_insert(0) += 1;
                }
                lib.projects.push(diag);
            }
            Err(e) => {
                *lib.by_kind.entry("invalid".into()).or_insert(0) += 1;
                lib.projects.push(ProjectDiagnostic {
                    id: sp
                        .dir
                        .file_name()
                        .and_then(|s| s.to_str())
                        .unwrap_or("")
                        .to_string(),
                    title: String::new(),
                    kind: "invalid".into(),
                    warnings: vec![e.clone()],
                    ..Default::default()
                });
            }
        }
    }

    lib.top_effects = effect_counts.into_iter().collect::<Vec<_>>();
    lib.top_effects
        .sort_by(|a, b| b.1.cmp(&a.1).then(a.0.cmp(&b.0)));
    lib.top_effects.truncate(40);
    lib.top_extensions_in_pkgs = ext_counts.into_iter().collect::<Vec<_>>();
    lib.top_extensions_in_pkgs
        .sort_by(|a, b| b.1.cmp(&a.1).then(a.0.cmp(&b.0)));
    lib.top_extensions_in_pkgs.truncate(30);
    lib
}
