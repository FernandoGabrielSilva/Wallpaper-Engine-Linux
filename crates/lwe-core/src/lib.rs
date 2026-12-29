pub mod diagnostic;
pub mod pkg;
pub mod project;
pub mod scan;
pub mod scene;
pub mod tex;

pub use diagnostic::{diagnose_library, diagnose_project, LibraryDiagnostic, ProjectDiagnostic};
pub use pkg::PkgArchive;
pub use project::{ProjectKind, WallpaperProject};
pub use scan::{scan_all_default_roots, scan_workshop_root, ScannedProject};
pub use scene::SceneSummary;
pub use tex::{decode_tex_bytes, decode_tex_file, TexImage};

#[cfg(test)]
mod tests {
    use super::*;
    use std::path::PathBuf;

    fn bunk_dir() -> PathBuf {
        PathBuf::from("/home/nandex/.local/share/Steam/steamapps/workshop/content/431960/2134765860")
    }

    #[test]
    fn project_kind_parses_known_types() {
        assert_eq!(ProjectKind::parse("scene"), ProjectKind::Scene);
        assert_eq!(ProjectKind::parse("video"), ProjectKind::Video);
        assert_eq!(ProjectKind::parse("web"), ProjectKind::Web);
        assert_eq!(ProjectKind::parse("application"), ProjectKind::Application);
        assert_eq!(ProjectKind::parse("anything"), ProjectKind::Unknown);
    }

    #[test]
    fn bunk_project_resolves_to_pkg() {
        let dir = bunk_dir();
        if !dir.exists() { eprintln!("skipping: bunk not present"); return; }
        let proj = WallpaperProject::load_dir(&dir).expect("load project");
        assert_eq!(proj.kind_enum(), ProjectKind::Scene);
        let src = proj.resolve_source().expect("resolve source");
        assert_eq!(src.extension().and_then(|s| s.to_str()), Some("pkg"));
    }

    #[test]
    fn bunk_pkg_contains_scene_and_textures() {
        let dir = bunk_dir();
        let pkg_path = dir.join("scene.pkg");
        if !pkg_path.exists() { eprintln!("skipping: bunk not present"); return; }
        let pkg = PkgArchive::open(&pkg_path).expect("open pkg");
        assert!(pkg.version.starts_with("PKGV"));
        assert!(pkg.contains("scene.json"));
        assert!(pkg.names().iter().any(|n| n.to_lowercase().ends_with(".tex")));
        assert_eq!(pkg.names().len(), 93);
    }

    #[test]
    fn bunk_scene_summary_reads_objects() {
        let dir = bunk_dir();
        let pkg_path = dir.join("scene.pkg");
        if !pkg_path.exists() { eprintln!("skipping: bunk not present"); return; }
        let pkg = PkgArchive::open(&pkg_path).expect("open pkg");
        let scene_bytes = pkg.read("scene.json").expect("scene.json");
        let tmp = std::env::temp_dir().join("lwe-test-scene.json");
        std::fs::write(&tmp, scene_bytes).unwrap();
        let summary = SceneSummary::from_scene_json(&tmp).expect("summary");
        assert!(summary.object_count >= 40);
    }
}
