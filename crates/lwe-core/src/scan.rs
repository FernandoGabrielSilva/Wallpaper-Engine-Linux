use crate::project::WallpaperProject;
use std::path::{Path, PathBuf};

#[derive(Debug, Clone)]
pub struct ScannedProject {
    pub dir: PathBuf,
    pub project: Result<WallpaperProject, String>,
}

pub fn default_steam_workshop_roots() -> Vec<PathBuf> {
    let mut roots = Vec::new();
    if let Some(home) = std::env::var_os("HOME") {
        let h = PathBuf::from(home);
        for p in [
            ".local/share/Steam/steamapps/workshop/content/431960",
            ".steam/steam/steamapps/workshop/content/431960",
            ".var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps/workshop/content/431960",
        ] {
            let root = h.join(p);
            if root.exists() {
                roots.push(root);
            }
        }
    }
    roots
}

pub fn scan_workshop_root(root: &Path) -> Vec<ScannedProject> {
    let mut out = Vec::new();
    let rd = match std::fs::read_dir(root) {
        Ok(r) => r,
        Err(_) => return out,
    };
    for entry in rd.flatten() {
        let dir = entry.path();
        if !dir.is_dir() {
            continue;
        }
        let pj = dir.join("project.json");
        if !pj.exists() {
            continue;
        }
        out.push(ScannedProject {
            project: WallpaperProject::load_dir(&dir),
            dir,
        });
    }
    out.sort_by(|a, b| a.dir.cmp(&b.dir));
    out
}

pub fn scan_all_default_roots() -> Vec<ScannedProject> {
    let mut out = Vec::new();
    for root in default_steam_workshop_roots() {
        out.extend(scan_workshop_root(&root));
    }
    out
}
