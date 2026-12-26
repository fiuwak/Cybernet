use crate::{Result, network, policy::domain};
use blake2::{Blake2s256, Digest};
use serde::{Deserialize, Serialize};
use std::{
    fs,
    io::{BufWriter, Write},
    net::IpAddr,
    path::PathBuf,
    time::UNIX_EPOCH,
};
#[derive(Clone, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct List {
    pub url: String,
    pub enabled: bool,
    pub hours: u64,
}
pub fn validate(lists: &[List]) -> Result<()> {
    let mut urls = std::collections::HashSet::new();
    if lists.len() > 64 {
        return Err("size");
    }
    for l in lists {
        network::validate_url(&l.url)?;
        if l.hours > 720 || !urls.insert(&l.url) {
            return Err("policy");
        }
    }
    Ok(())
}
fn path(key: &str) -> PathBuf {
    #[cfg(windows)]
    let root =
        PathBuf::from(std::env::var_os("LOCALAPPDATA").expect("LOCALAPPDATA")).join("CyberNet");
    #[cfg(unix)]
    let root = std::env::var_os("XDG_CONFIG_HOME")
        .map(PathBuf::from)
        .unwrap_or_else(|| PathBuf::from(std::env::var_os("HOME").expect("HOME")).join(".config"))
        .join("cybernet");
    root.join("filters")
        .join(format!("{:x}", Blake2s256::digest(key)))
}
pub fn database(ls: &[List]) -> Option<PathBuf> {
    let mut urls: Vec<_> = ls
        .iter()
        .filter(|l| l.enabled)
        .map(|l| l.url.as_str())
        .collect();
    urls.sort_unstable();
    (!urls.is_empty()).then(|| path(&format!("db:{}", urls.join("\n"))).with_extension("json"))
}
fn stamp(l: &List) -> u64 {
    fs::metadata(path(&l.url))
        .and_then(|m| m.modified())
        .ok()
        .and_then(|t| t.duration_since(UNIX_EPOCH).ok())
        .map_or(0, |t| t.as_secs())
}
pub fn status(ls: &[List]) -> serde_json::Value {
    let count = database(ls)
        .and_then(|p| fs::read_to_string(p.with_extension("count")).ok())
        .and_then(|n| n.parse::<usize>().ok())
        .unwrap_or_default();
    serde_json::json!({"dates":ls.iter().map(stamp).collect::<Vec<_>>(),"count":count})
}
fn due(l: &List) -> bool {
    let last = stamp(l);
    last == 0
        || (l.hours > 0
            && UNIX_EPOCH.elapsed().unwrap_or_default().as_secs() >= last + l.hours * 3600)
}
pub fn needed(ls: &[List]) -> bool {
    database(ls).is_some_and(|p| !p.is_file() || ls.iter().any(|l| l.enabled && due(l)))
}
fn parse(body: &str) -> Result<String> {
    let mut out = String::new();
    let mut skips = 0;
    for line in body.lines() {
        let line = line.split('#').next().unwrap_or("").trim();
        if line.is_empty() || line.starts_with(['!', '[']) {
            continue;
        }
        if line.starts_with('<') {
            return Err("format");
        }
        let mut parts = line.split_whitespace();
        let first = parts.next().ok_or("format")?;
        let host = if first.parse::<IpAddr>().is_ok() {
            parts.next().unwrap_or("")
        } else {
            first
        };
        let name = host
            .trim_start_matches("||")
            .trim_end_matches('^')
            .trim_start_matches("*.")
            .to_ascii_lowercase();
        if parts.next().is_some() || !domain(&name) || name.parse::<IpAddr>().is_ok() {
            skips += 1;
            continue;
        }
        out.push_str(&name);
        out.push('\n');
    }
    if out.is_empty() || skips > out.lines().count() {
        return Err("format");
    }
    Ok(out)
}
fn atomic(
    p: &std::path::Path,
    write: impl FnOnce(&mut BufWriter<fs::File>) -> std::io::Result<()>,
) -> Result<()> {
    let tmp = p.with_extension("part");
    let save = || -> std::io::Result<()> {
        let mut f = BufWriter::new(fs::File::create(&tmp)?);
        write(&mut f)?;
        f.flush()?;
        f.get_ref().sync_all()?;
        drop(f);
        fs::rename(&tmp, p)
    };
    save().map_err(|_| {
        let _ = fs::remove_file(tmp);
        "storage"
    })
}
pub fn refresh(ls: &[List], force: bool) -> Result<()> {
    validate(ls)?;
    let db = database(ls).ok_or("policy")?;
    fs::create_dir_all(db.parent().ok_or("storage")?).map_err(|_| "storage")?;
    let mut failed = false;
    let mut merged = String::new();
    for l in ls.iter().filter(|l| l.enabled) {
        let p = path(&l.url);
        if force || due(l) {
            let res = network::download_body(
                &l.url,
                concat!("CyberNet/", env!("CARGO_PKG_VERSION")),
                None,
                24 * 1024 * 1024,
            )
            .and_then(|(body, _, _)| parse(&body))
            .and_then(|v| {
                if fs::metadata(&p).is_ok_and(|m| m.len() > 4 * v.len() as u64) {
                    return Err("format");
                }
                atomic(&p, |w| w.write_all(v.as_bytes()))
            });
            if res.is_err() {
                failed = true
            }
        }
        if merged.len() as u64 + fs::metadata(&p).map_err(|_| "fetch")?.len() > 64 * 1024 * 1024 {
            return Err("size");
        }
        use std::io::Read;
        fs::File::open(p)
            .and_then(|mut f| f.read_to_string(&mut merged))
            .map_err(|_| "storage")?;
    }
    let mut names: Vec<_> = merged.lines().collect();
    names.sort_unstable();
    names.dedup();
    if names.is_empty() || names.iter().any(|d| !domain(d)) {
        return Err("format");
    }
    atomic(&db, |w| {
        w.write_all(br#"{"version":3,"rules":[{"domain_suffix":"#)?;
        serde_json::to_writer(&mut *w, &names)?;
        w.write_all(b"}]}")
    })?;
    atomic(&db.with_extension("count"), |w| {
        write!(w, "{}", names.len())
    })?;
    if failed { Err("fetch") } else { Ok(()) }
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn formats() {
        assert_eq!(
            parse("# test\n||Ad.example^\n*.cdn.test\n0.0.0.0 xyz.org\n@@||except.test^").unwrap(),
            "ad.example\ncdn.test\nxyz.org\n"
        );
        assert!(parse("<html>\na.org").is_err());
        assert!(parse("!empty").is_err());
    }
}
