use serde::{Deserialize, Serialize};
use std::fs;
use std::path::{Path, PathBuf};

#[derive(Debug, Clone, Serialize, Deserialize, PartialEq, Eq, Default)]
#[serde(rename_all = "lowercase")]
pub enum ProjectKind {
    Scene,
    Video,
    Web,
    Application,
    #[default]
    Unknown,
}

impl ProjectKind {
    pub fn parse(s: &str) -> Self {
        match s.trim().to_lowercase().as_str() {
            "scene" => Self::Scene,
            "video" => Self::Video,
            "web" => Self::Web,
            "application" | "app" => Self::Application,
            _ => Self::Unknown,
        }
    }
    pub fn as_str(&self) -> &'static str {
        match self {
            Self::Scene => "scene",
            Self::Video => "video",
            Self::Web => "web",
            Self::Application => "application",
            Self::Unknown => "unknown",
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct WallpaperProject {
    pub title: Option<String>,
    #[serde(rename = "type")]
    pub kind: Option<String>,
    pub file: Option<String>,
    pub preview: Option<String>,
    #[serde(default)]
    pub tags: Vec<String>,
    pub description: Option<String>,
    #[serde(skip)]
    pub path: PathBuf,
}

impl WallpaperProject {
    pub fn load_dir(dir: &Path) -> Result<Self, String> {
        let project_path = dir.join("project.json");
        let raw = fs::read_to_string(&project_path)
            .map_err(|e| format!("read {}: {e}", project_path.display()))?;
        let mut proj: WallpaperProject = serde_json::from_str(&raw)
            .map_err(|e| format!("parse {}: {e}", project_path.display()))?;
        proj.path = dir.to_path_buf();
        Ok(proj)
    }

    pub fn main_file(&self) -> Option<PathBuf> {
        let file = self.file.as_deref().unwrap_or("scene.json");
        Some(self.path.join(file))
    }

    pub fn kind_enum(&self) -> ProjectKind {
        self.kind
            .as_deref()
            .map(ProjectKind::parse)
            .unwrap_or(ProjectKind::Unknown)
    }

    /// Resolve the actual content source. Handles common WE case where project.json
    /// declares scene.json but content is packaged as scene.pkg.
    pub fn resolve_source(&self) -> Option<PathBuf> {
        if let Some(f) = self.file.as_deref() {
            let p = self.path.join(f);
            if p.exists() {
                return Some(p);
            }
        }
        let pkg = self.path.join("scene.pkg");
        if pkg.exists() {
            return Some(pkg);
        }
        let scene = self.path.join("scene.json");
        if scene.exists() {
            return Some(scene);
        }
        let gif = self.path.join("gifscene.pkg");
        if gif.exists() {
            return Some(gif);
        }
        // try first video/html
        if let Ok(rd) = fs::read_dir(&self.path) {
            for e in rd.flatten() {
                let p = e.path();
                let ext = p
                    .extension()
                    .and_then(|s| s.to_str())
                    .unwrap_or("")
                    .to_lowercase();
                if ["mp4", "webm", "html", "htm", "gif"].contains(&ext.as_str()) {
                    return Some(p);
                }
            }
        }
        None
    }
}
