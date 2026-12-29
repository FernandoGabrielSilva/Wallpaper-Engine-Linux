use lwe_core::{PkgArchive, WallpaperProject, SceneSummary};
use std::env;
use std::path::PathBuf;

fn main() {
    let mut args = env::args().skip(1);
    let cmd = args.next().unwrap_or_else(|| "help".into());
    match cmd.as_str() {
        "inspect" => {
            let path = PathBuf::from(args.next().expect("path"));
            let proj = WallpaperProject::load_dir(&path).expect("load project");
            println!("title: {}", proj.title.clone().unwrap_or_default());
            println!("type: {}", proj.kind.clone().unwrap_or_default());
            println!("file: {}", proj.file.clone().unwrap_or_default());
            let mut main = proj.main_file().unwrap();
            if !main.exists() {
                // Common WE case: project.json says scene.json but actual content is scene.pkg
                let pkg = path.join("scene.pkg");
                if pkg.exists() { main = pkg; }
            }
            println!("main: {}", main.display());
            if main.extension().and_then(|s| s.to_str()) == Some("pkg") {
                match PkgArchive::open(&main) {
                    Ok(pkg) => {
                        println!("pkg version: {}", pkg.version);
                        println!("pkg entries: {}", pkg.names().len());
                        for n in pkg.names().iter().take(30) { println!("  - {n}"); }
                        if pkg.contains("scene.json") {
                            println!("scene.json: present (needs extraction/materialization to inspect objects)");
                        } else {
                            println!("scene.json: NOT FOUND");
                        }
                    }
                    Err(e) => println!("pkg parse error: {e}"),
                }
            } else if main.exists() {
                let summary = SceneSummary::from_scene_json(&main).expect("scene summary");
                println!("{}", serde_json::to_string_pretty(&summary).unwrap());
            } else {
                println!("main file missing: {}", main.display());
            }
        }
        _ => {
            eprintln!("usage: lwe-cli inspect <wallpaper-dir>");
        }
    }
}
