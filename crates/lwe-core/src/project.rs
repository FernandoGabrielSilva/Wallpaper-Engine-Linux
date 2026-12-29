use serde::{Deserialize, Serialize};
use std::fs;
use std::path::{Path, PathBuf};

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
}
