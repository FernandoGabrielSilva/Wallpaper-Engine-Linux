use std::collections::BTreeMap;
use std::fs;
use std::path::{Path, PathBuf};

#[derive(Debug, Clone)]
pub struct PkgEntry {
    pub name: String,
    pub offset: usize,
    pub size: usize,
}

#[derive(Debug, Clone, Default)]
pub struct PkgArchive {
    pub path: PathBuf,
    pub version: String,
    entries: BTreeMap<String, PkgEntry>,
    data: Vec<u8>,
}

impl PkgArchive {
    pub fn open(path: &Path) -> Result<Self, String> {
        let bytes = fs::read(path).map_err(|e| format!("read {}: {e}", path.display()))?;
        if bytes.len() < 16 {
            return Err("pkg too small".into());
        }
        let mut off = 0usize;
        let read_u32 = |b: &[u8], off: &mut usize| -> Result<u32, String> {
            if *off + 4 > b.len() {
                return Err("truncated pkg".into());
            }
            let v = u32::from_le_bytes(b[*off..*off + 4].try_into().unwrap());
            *off += 4;
            Ok(v)
        };
        let magic_len = read_u32(&bytes, &mut off)? as usize;
        if magic_len < 4 || magic_len > 64 || off + magic_len > bytes.len() {
            return Err("invalid pkg magic".into());
        }
        let version = String::from_utf8_lossy(&bytes[off..off + magic_len]).to_string();
        off += magic_len;
        if !version.starts_with("PKGV") {
            return Err(format!("unsupported pkg magic: {version}"));
        }
        let entry_count = read_u32(&bytes, &mut off)? as usize;
        let mut entries = BTreeMap::new();
        for _ in 0..entry_count {
            let name_len = read_u32(&bytes, &mut off)? as usize;
            if off + name_len > bytes.len() {
                return Err("truncated pkg entry name".into());
            }
            let name = String::from_utf8_lossy(&bytes[off..off + name_len]).to_string();
            off += name_len;
            let entry_offset = read_u32(&bytes, &mut off)? as usize;
            let size = read_u32(&bytes, &mut off)? as usize;
            entries.insert(
                name.to_lowercase(),
                PkgEntry {
                    name,
                    offset: entry_offset,
                    size,
                },
            );
        }
        let data = bytes[off..].to_vec();
        // Validate bounds
        for e in entries.values() {
            if e.offset + e.size > data.len() {
                return Err(format!("pkg entry out of bounds: {}", e.name));
            }
        }
        Ok(Self {
            path: path.to_path_buf(),
            version,
            entries,
            data,
        })
    }

    pub fn names(&self) -> Vec<String> {
        self.entries.values().map(|e| e.name.clone()).collect()
    }

    pub fn contains(&self, name: &str) -> bool {
        self.entries.contains_key(&name.to_lowercase())
    }

    pub fn read(&self, name: &str) -> Result<Vec<u8>, String> {
        let e = self
            .entries
            .get(&name.to_lowercase())
            .ok_or_else(|| format!("missing entry: {name}"))?;
        Ok(self.data[e.offset..e.offset + e.size].to_vec())
    }

    pub fn materialize(&self, out_dir: &Path) -> Result<PathBuf, String> {
        fs::create_dir_all(out_dir).map_err(|e| format!("create {}: {e}", out_dir.display()))?;
        for e in self.entries.values() {
            // Safety: reject traversal
            if e.name.contains("..") || e.name.starts_with('/') || e.name.contains(':') {
                return Err(format!("unsafe pkg entry: {}", e.name));
            }
            let rel = e.name.replace('\\', "/");
            let out = out_dir.join(&rel);
            if let Some(parent) = out.parent() {
                fs::create_dir_all(parent)
                    .map_err(|e| format!("mkdir {}: {e}", parent.display()))?;
            }
            fs::write(&out, &self.data[e.offset..e.offset + e.size])
                .map_err(|e| format!("write {}: {e}", out.display()))?;
        }
        Ok(out_dir.to_path_buf())
    }
}
