use lwe_core::{
    diagnose_library, scan_all_default_roots, scan_workshop_root, PkgArchive, SceneSummary,
    WallpaperProject,
};
use std::env;
use std::path::PathBuf;

fn main() {
    let mut args = env::args().skip(1);
    let cmd = args.next().unwrap_or_else(|| "help".into());
    match cmd.as_str() {
        "inspect" => cmd_inspect(args),
        "scan" => cmd_scan(args),
        "diagnose" => cmd_diagnose(args),
        _ => {
            eprintln!("lwe-cli (Rust core)");
            eprintln!("usage:");
            eprintln!("  lwe-cli inspect <wallpaper-dir>");
            eprintln!("  lwe-cli scan [workshop-root]");
            eprintln!("  lwe-cli diagnose [workshop-root] [--json out.json] [--limit N]");
        }
    }
}

fn cmd_inspect(mut args: impl Iterator<Item = String>) {
    let path = PathBuf::from(args.next().expect("path"));
    let proj = WallpaperProject::load_dir(&path).expect("load project");
    println!("title: {}", proj.title.clone().unwrap_or_default());
    println!("type: {}", proj.kind.clone().unwrap_or_default());
    println!("file: {}", proj.file.clone().unwrap_or_default());
    let source = proj.resolve_source();
    println!(
        "source: {}",
        source
            .as_ref()
            .map(|p| p.display().to_string())
            .unwrap_or_else(|| "<none>".into())
    );
    if let Some(main) = source {
        if main.extension().and_then(|s| s.to_str()) == Some("pkg") {
            match PkgArchive::open(&main) {
                Ok(pkg) => {
                    println!("pkg version: {}", pkg.version);
                    println!("pkg entries: {}", pkg.names().len());
                    for n in pkg.names().iter().take(30) {
                        println!("  - {n}");
                    }
                    if pkg.contains("scene.json") {
                        println!("scene.json: present inside pkg");
                    } else {
                        println!("scene.json: NOT FOUND");
                    }
                }
                Err(e) => println!("pkg parse error: {e}"),
            }
        } else if main.extension().and_then(|s| s.to_str()) == Some("json") && main.exists() {
            let summary = SceneSummary::from_scene_json(&main).expect("scene summary");
            println!("{}", serde_json::to_string_pretty(&summary).unwrap());
        } else {
            println!("main file: {}", main.display());
        }
    } else {
        println!("no source resolved");
    }
}

fn cmd_scan(mut args: impl Iterator<Item = String>) {
    let projects = if let Some(root) = args.next() {
        scan_workshop_root(&PathBuf::from(root))
    } else {
        scan_all_default_roots()
    };
    println!("projects: {}", projects.len());
    let mut by_kind: std::collections::BTreeMap<String, usize> = std::collections::BTreeMap::new();
    let mut errors = 0usize;
    for sp in &projects {
        match &sp.project {
            Ok(p) => {
                *by_kind
                    .entry(p.kind.clone().unwrap_or_else(|| "unknown".into()))
                    .or_insert(0) += 1;
            }
            Err(_) => {
                errors += 1;
            }
        }
    }
    for (k, v) in &by_kind {
        println!("  {k}: {v}");
    }
    if errors > 0 {
        println!("  invalid: {errors}");
    }
}

fn cmd_diagnose(args: impl Iterator<Item = String>) {
    let mut root: Option<PathBuf> = None;
    let mut json_out: Option<PathBuf> = None;
    let mut limit: Option<usize> = None;
    let rest: Vec<String> = args.collect();
    let mut i = 0;
    while i < rest.len() {
        match rest[i].as_str() {
            "--json" => {
                json_out = Some(PathBuf::from(&rest[i + 1]));
                i += 2;
            }
            "--limit" => {
                limit = Some(rest[i + 1].parse().unwrap());
                i += 2;
            }
            v => {
                root = Some(PathBuf::from(v));
                i += 1;
            }
        }
    }
    let projects = if let Some(r) = root {
        scan_workshop_root(&r)
    } else {
        scan_all_default_roots()
    };
    let mut diag = diagnose_library(&projects);
    if let Some(l) = limit {
        diag.projects.truncate(l);
    }

    println!("=== Linux Wallpaper Engine - Library Diagnostic (Rust) ===");
    println!("total_projects: {}", diag.total_projects);
    println!("by_kind:");
    for (k, v) in &diag.by_kind {
        println!("  {k}: {v}");
    }
    println!("pkg_projects: {}", diag.pkg_projects);
    println!("scene_pkg_projects: {}", diag.scene_pkg_projects);
    println!("video_projects: {}", diag.video_projects);
    println!("web_projects: {}", diag.web_projects);
    println!("unknown_projects: {}", diag.unknown_projects);
    println!("top_effects:");
    for (name, count) in diag.top_effects.iter().take(25) {
        println!("  {count}\t{name}");
    }
    println!("top_pkg_extensions:");
    for (name, count) in diag.top_extensions_in_pkgs.iter().take(20) {
        println!("  {count}\t{name}");
    }

    // resource presence summary
    let mut resource_counts: std::collections::BTreeMap<String, usize> =
        std::collections::BTreeMap::new();
    let mut warning_counts: std::collections::BTreeMap<String, usize> =
        std::collections::BTreeMap::new();
    for p in &diag.projects {
        for r in &p.detected_resources {
            *resource_counts.entry(r.clone()).or_insert(0) += 1;
        }
        for w in &p.warnings {
            *warning_counts.entry(w.clone()).or_insert(0) += 1;
        }
    }
    println!("resource_presence:");
    let mut rc: Vec<_> = resource_counts.into_iter().collect();
    rc.sort_by(|a, b| b.1.cmp(&a.1));
    for (k, v) in rc {
        println!("  {v}\t{k}");
    }
    println!("warnings:");
    let mut wc: Vec<_> = warning_counts.into_iter().collect();
    wc.sort_by(|a, b| b.1.cmp(&a.1));
    for (k, v) in wc.iter().take(15) {
        println!("  {v}\t{k}");
    }

    if let Some(out) = json_out {
        std::fs::write(&out, serde_json::to_string_pretty(&diag).unwrap()).expect("write json");
        println!("json_written: {}", out.display());
    }
}
