use crate::{Result, model::Data};
use argon2::Argon2;
use chacha20poly1305::{KeyInit, XChaCha20Poly1305, XNonce, aead::Aead};
use std::{
    fs::{self, File, OpenOptions},
    io::Write,
    path::PathBuf,
};
#[cfg(unix)]
use std::{
    os::unix::fs::{OpenOptionsExt, PermissionsExt},
    process::{Command, Stdio},
};
use zeroize::Zeroizing;

type Key = Zeroizing<[u8; 32]>;
pub fn random<const N: usize>() -> Result<[u8; N]> {
    let mut a = [0; N];
    getrandom::fill(&mut a).map_err(|_| "storage")?;
    Ok(a)
}
fn derive(pass: &str, salt: &[u8]) -> Result<Key> {
    let mut key = Key::default();
    Argon2::default()
        .hash_password_into(pass.as_bytes(), salt, &mut *key)
        .map_err(|_| "storage")?;
    Ok(key)
}
#[cfg(windows)]
fn system(create: bool) -> Result<Key> {
    credential("CyberNet.Vault.v1", create)
}
#[cfg(windows)]
fn credential(name: &str, create: bool) -> Result<Key> {
    use windows_sys::Win32::{
        Foundation::{ERROR_NOT_FOUND, GetLastError},
        Security::Credentials::*,
    };
    let mut target: Vec<u16> = name.encode_utf16().chain([0]).collect();
    let mut found = std::ptr::null_mut();
    // SAFETY: target is NUL terminated. Copy only an exact 32-byte blob, then release the OS allocation.
    unsafe {
        if CredReadW(target.as_ptr(), CRED_TYPE_GENERIC, 0, &mut found) != 0 {
            let mut k = Key::default();
            let ok = (*found).CredentialBlobSize == 32 && !(*found).CredentialBlob.is_null();
            if ok {
                k.copy_from_slice(std::slice::from_raw_parts((*found).CredentialBlob, 32));
            }
            CredFree(found.cast());
            return if ok { Ok(k) } else { Err("storage") };
        }
        if GetLastError() != ERROR_NOT_FOUND || name == "HackNet.Vault.v1" {
            return Err("unlock");
        }
    }
    let mut k = if create {
        Key::new(random()?)
    } else {
        credential("HackNet.Vault.v1", false)?
    };
    let credential = CREDENTIALW {
        Type: CRED_TYPE_GENERIC,
        TargetName: target.as_mut_ptr(),
        CredentialBlob: k.as_mut_ptr(),
        CredentialBlobSize: 32,
        Persist: CRED_PERSIST_LOCAL_MACHINE,
        ..Default::default()
    };
    // SAFETY: pointers in credential refer to live Rust buffers for this synchronous write.
    if unsafe { CredWriteW(&credential, 0) } == 0 {
        return Err("storage");
    }
    Ok(k)
}
#[cfg(unix)]
fn system(create: bool) -> Result<Key> {
    use base64::{Engine, engine::general_purpose::STANDARD};
    let attrs = ["application", "cybernet", "version", "1"];
    let tool = "/usr/bin/secret-tool";
    if let Ok(o) = Command::new(tool)
        .arg("lookup")
        .args(attrs)
        .stderr(Stdio::null())
        .output()
        && o.status.success()
    {
        let k = STANDARD
            .decode(String::from_utf8_lossy(&o.stdout).trim())
            .map_err(|_| "storage")?;
        return Ok(Key::new(k.try_into().map_err(|_| "storage")?));
    }
    if !create {
        return Err("unlock");
    }
    let k = Key::new(random()?);
    let mut child = Command::new(tool)
        .args(["store", "--label=CyberNet"])
        .args(attrs)
        .stdin(Stdio::piped())
        .stderr(Stdio::null())
        .spawn()
        .map_err(|_| "storage")?;
    child
        .stdin
        .take()
        .ok_or("storage")?
        .write_all(STANDARD.encode(*k).as_bytes())
        .map_err(|_| "storage")?;
    if !child.wait().is_ok_and(|s| s.success()) {
        return Err("storage");
    }
    Ok(k)
}
pub struct Vault {
    pub dir: PathBuf,
    _lock: File,
    key: Option<Key>,
    header: Vec<u8>,
}
impl Vault {
    pub fn open(dir: PathBuf) -> Result<Self> {
        fs::create_dir_all(&dir).map_err(|_| "storage")?;
        #[cfg(unix)]
        fs::set_permissions(&dir, fs::Permissions::from_mode(0o700)).map_err(|_| "storage")?;
        let mut opts = OpenOptions::new();
        #[cfg(unix)]
        opts.mode(0o600);
        let lock = opts
            .create(true)
            .truncate(false)
            .write(true)
            .open(dir.join("instance"))
            .map_err(|_| "storage")?;
        lock.try_lock().map_err(|_| "busy")?;
        Ok(Self {
            dir,
            _lock: lock,
            key: None,
            header: vec![],
        })
    }
    /// Stable per installation and HTTPS origin. No account data or hardware serials.
    pub fn device_id(&self, url: &str) -> Result<String> {
        use blake2::{Blake2s256, Digest};
        let u = url::Url::parse(url).map_err(|_| "url")?;
        if u.scheme() != "https"
            || u.host_str().is_none()
            || !u.username().is_empty()
            || u.password().is_some()
        {
            return Err("url");
        }
        let path = self.dir.join("device.seed");
        let mut opts = OpenOptions::new();
        opts.write(true).create_new(true);
        #[cfg(unix)]
        opts.mode(0o600);
        let seed = match opts.open(&path) {
            Ok(mut file) => {
                let seed = Zeroizing::new(random::<32>()?);
                file.write_all(&*seed)
                    .and_then(|_| file.sync_all())
                    .map_err(|_| "storage")?;
                seed
            }
            Err(e) if e.kind() == std::io::ErrorKind::AlreadyExists => {
                let mut seed = Zeroizing::new([0u8; 32]);
                let mut opts = OpenOptions::new();
                opts.read(true);
                #[cfg(unix)]
                opts.custom_flags(libc::O_NOFOLLOW);
                let mut file = opts.open(path).map_err(|_| "storage")?;
                if file.metadata().map_err(|_| "storage")?.len() != 32 {
                    return Err("storage");
                }
                std::io::Read::read_exact(&mut file, &mut *seed).map_err(|_| "storage")?;
                seed
            }
            Err(_) => return Err("storage"),
        };
        let mut hash = Blake2s256::new();
        hash.update(seed.as_slice());
        hash.update(u.origin().ascii_serialization());
        Ok(format!("{:x}", hash.finalize())[..32].to_owned())
    }
    // Only legacy files use a password. New stores are always opened automatically.
    pub fn initial_tun(&self) -> bool {
        !fs::read(self.dir.join("tun.mode")).is_ok_and(|v| v == b"0")
    }
    pub fn status(&self) -> &'static str {
        if self.key.is_some() {
            "saved"
        } else if self.header.get(4) == Some(&0) {
            "migration"
        } else {
            "locked"
        }
    }
    #[cfg(unix)]
    fn local_key(&self, create: bool) -> Result<Key> {
        let path = self.dir.join("vault.key");
        if create && !path.try_exists().map_err(|_| "storage")? {
            let key = Key::new(random()?);
            let mut f = OpenOptions::new()
                .create_new(true)
                .write(true)
                .mode(0o600)
                .open(&path)
                .map_err(|_| "storage")?;
            f.write_all(&*key)
                .and_then(|_| f.sync_all())
                .map_err(|_| "storage")?;
            return Ok(key);
        }
        let mut f = OpenOptions::new()
            .read(true)
            .custom_flags(libc::O_NOFOLLOW)
            .open(path)
            .map_err(|_| "storage")?;
        let meta = f.metadata().map_err(|_| "storage")?;
        if !meta.is_file() || meta.len() != 32 || meta.permissions().mode() & 0o077 != 0 {
            return Err("storage");
        }
        let mut key = Key::default();
        std::io::Read::read_exact(&mut f, &mut *key).map_err(|_| "storage")?;
        Ok(key)
    }
    fn auto_key(&self, mode: u8, create: bool) -> Result<(u8, Key)> {
        #[cfg(unix)]
        if mode == 2 || (create && !std::path::Path::new("/usr/bin/secret-tool").exists()) {
            return Ok((2, self.local_key(create)?));
        }
        if mode != 1 {
            return Err("storage");
        }
        let key = system(create)?;
        if create && *system(false)? != *key {
            return Err("storage");
        }
        Ok((1, key))
    }
    pub fn load(&mut self, data: &mut Data) -> Result<()> {
        self.open_inner(None, data)
    }
    pub fn migrate(&mut self, pass: &str, data: &mut Data) -> Result<()> {
        if self.status() != "migration" || pass.is_empty() {
            return Err("unlock");
        }
        self.open_inner(Some(pass), data)
    }
    fn open_inner(&mut self, pass: Option<&str>, data: &mut Data) -> Result<()> {
        if self.key.is_some() {
            return Err("storage");
        }
        let path = self.dir.join("vault");
        let new = !path.try_exists().map_err(|_| "storage")?;
        if new && pass.is_some() {
            return Err("storage");
        }
        let mut next;
        let mut rewrite = new;
        let mut header = b"HN01".to_vec();
        header.push(1);
        header.extend(random::<16>()?);
        let mut key;
        if new {
            next = data.clone();
            (header[4], key) = self.auto_key(1, true)?;
        } else {
            let file = fs::read(&path).map_err(|_| "storage")?;
            if file.len() < 61 || &file[..4] != b"HN01" {
                return Err("storage");
            }
            header.copy_from_slice(&file[..21]);
            let legacy = header[4] == 0;
            key = if legacy {
                self.header.clone_from(&header);
                derive(pass.ok_or("migration")?, &header[5..])?
            } else {
                self.auto_key(header[4], false)?.1
            };
            let bytes = Zeroizing::new(
                XChaCha20Poly1305::new((&*key).into())
                    .decrypt(XNonce::from_slice(&file[21..45]), &file[45..])
                    .map_err(|_| "unlock")?,
            );
            next = serde_json::from_slice(&bytes).map_err(|_| "storage")?;
            next.prefs.validate()?;
            rewrite = next.migrate_groups()? || legacy;
            if rewrite {
                // Keep the original encrypted bytes, without overwriting an earlier backup.
                let backup = self.dir.join("vault.pre-013");
                if !backup.try_exists().map_err(|_| "storage")? {
                    let mut opts = OpenOptions::new();
                    #[cfg(unix)]
                    opts.mode(0o600);
                    let mut f = opts
                        .create_new(true)
                        .write(true)
                        .open(backup)
                        .map_err(|_| "storage")?;
                    f.write_all(&file)
                        .and_then(|_| f.sync_all())
                        .map_err(|_| "storage")?;
                }
            }
            if legacy {
                (header[4], key) = self.auto_key(1, true)?;
                header[5..].copy_from_slice(&random::<16>()?);
            }
        }
        self.key = Some(key);
        let prior = std::mem::replace(&mut self.header, header);
        if rewrite && self.save(&next).is_err() {
            self.key = None;
            self.header = prior;
            return Err("storage");
        }
        *data = next;
        Ok(())
    }
    pub fn checkpoint(&self, data: &Data) -> Result<()> {
        self.write_encrypted(data, "vault.backup")
    }
    pub fn restore(&self) -> Result<Data> {
        self.restore_file("vault.backup")
    }
    pub fn snapshots(&self) -> Result<Vec<u64>> {
        let mut days = Vec::new();
        for entry in fs::read_dir(&self.dir).map_err(|_| "backup")?.flatten() {
            if let Some(name) = entry.file_name().to_str()
                && let Some(s) = name.strip_prefix("vault.day.")
                && let Ok(day) = s.parse::<u64>()
                && day <= 3_000_000
                && day.to_string() == s
                && entry.file_type().is_ok_and(|t| t.is_file())
            {
                days.push(day)
            }
        }
        days.sort_unstable_by(|a, b| b.cmp(a));
        Ok(days)
    }
    pub fn restore_day(&self, day: u64) -> Result<Data> {
        if !self.snapshots()?.contains(&day) {
            return Err("backup");
        }
        self.restore_file(&format!("vault.day.{day}"))
    }
    pub fn daily(&self, data: &Data) -> Result<()> {
        if data.prefs.backup_days == 0 {
            return Ok(());
        }
        let day = std::time::SystemTime::now()
            .duration_since(std::time::UNIX_EPOCH)
            .map_err(|_| "backup")?
            .as_secs()
            / 86400;
        self.snapshot_on(data, day)
    }
    fn snapshot_on(&self, data: &Data, day: u64) -> Result<()> {
        let name = format!("vault.day.{day}");
        if self.dir.join(&name).try_exists().map_err(|_| "backup")? {
            return Ok(());
        }
        self.write_encrypted(data, &name)?;
        for old in self
            .snapshots()?
            .into_iter()
            .filter(|v| *v <= day)
            .skip(data.prefs.backup_days as usize)
        {
            let path = self.dir.join(format!("vault.day.{old}"));
            let mut prefix = [0u8; 21];
            use std::io::Read;
            if File::open(&path)
                .and_then(|mut f| f.read_exact(&mut prefix))
                .is_ok()
                && prefix.as_slice() == self.header
            {
                fs::remove_file(path).map_err(|_| "backup")?
            }
        }
        Ok(())
    }
    fn restore_file(&self, name: &str) -> Result<Data> {
        let file = fs::read(self.dir.join(name)).map_err(|_| "backup")?;
        if file.len() < 61 || !file.starts_with(&self.header) {
            return Err("backup");
        }
        let key = self.key.as_ref().ok_or("storage")?;
        let bytes = Zeroizing::new(
            XChaCha20Poly1305::new((&**key).into())
                .decrypt(XNonce::from_slice(&file[21..45]), &file[45..])
                .map_err(|_| "backup")?,
        );
        let data: Data = serde_json::from_slice(&bytes).map_err(|_| "backup")?;
        data.prefs.validate()?;
        Ok(data)
    }
    pub fn save(&self, d: &Data) -> Result<()> {
        self.write_encrypted(d, "vault")
    }
    fn write_encrypted(&self, d: &Data, name: &str) -> Result<()> {
        let Some(key) = self.key.as_ref() else {
            return Err("storage");
        };
        let nonce = random::<24>()?;
        let bytes = Zeroizing::new(serde_json::to_vec(d).map_err(|_| "storage")?);
        let ct = XChaCha20Poly1305::new((&**key).into())
            .encrypt(XNonce::from_slice(&nonce), bytes.as_slice())
            .map_err(|_| "storage")?;
        let tmp = self.dir.join("vault.new");
        let mut opts = OpenOptions::new();
        #[cfg(unix)]
        opts.mode(0o600).custom_flags(libc::O_NOFOLLOW);
        let mut f = opts
            .write(true)
            .create(true)
            .truncate(true)
            .open(&tmp)
            .map_err(|_| "storage")?;
        f.write_all(&self.header)
            .and_then(|_| f.write_all(&nonce))
            .and_then(|_| f.write_all(&ct))
            .and_then(|_| f.sync_all())
            .and_then(|_| fs::rename(tmp, self.dir.join(name)))
            .map_err(|_| "storage")
    }
}

// HNP1 fixes the KDF parameters and the envelope layout independently of vault keys.
const PORTABLE_LIMIT: u64 = 64 * 1024 * 1024;
fn portable_key(pass: &str, salt: &[u8]) -> Result<Key> {
    if pass.chars().count() < 12 || pass.len() > 1024 {
        return Err("pass_length");
    }
    let mut key = Key::default();
    let params = argon2::Params::new(65536, 3, 1, Some(32)).map_err(|_| "portable")?;
    Argon2::new(argon2::Algorithm::Argon2id, argon2::Version::V0x13, params)
        .hash_password_into(pass.as_bytes(), salt, &mut *key)
        .map_err(|_| "portable")?;
    Ok(key)
}
pub fn portable_save(path: &std::path::Path, pass: &str, d: &Data) -> Result<()> {
    use chacha20poly1305::aead::Payload;
    let salt = random::<16>()?;
    let nonce = random::<24>()?;
    let key = portable_key(pass, &salt)?;
    let plain = Zeroizing::new(serde_json::to_vec(d).map_err(|_| "portable")?);
    if plain.len() as u64 + 60 > PORTABLE_LIMIT {
        return Err("size");
    }
    let cipher = XChaCha20Poly1305::new((&*key).into())
        .encrypt(
            XNonce::from_slice(&nonce),
            Payload {
                msg: &plain,
                aad: b"HNP1",
            },
        )
        .map_err(|_| "portable")?;
    let mut opts = OpenOptions::new();
    #[cfg(unix)]
    opts.mode(0o600);
    let mut f = opts
        .write(true)
        .create_new(true)
        .open(path)
        .map_err(|_| "new_file")?;
    f.write_all(b"HNP1")
        .and_then(|_| f.write_all(&salt))
        .and_then(|_| f.write_all(&nonce))
        .and_then(|_| f.write_all(&cipher))
        .and_then(|_| f.sync_all())
        .map_err(|_| "portable")
}
pub fn portable_load(path: &std::path::Path, pass: &str) -> Result<Data> {
    use chacha20poly1305::aead::Payload;
    use std::io::Read;
    let mut file = vec![];
    if !path.is_file() {
        return Err("portable");
    }
    File::open(path)
        .map_err(|_| "portable")?
        .take(PORTABLE_LIMIT + 1)
        .read_to_end(&mut file)
        .map_err(|_| "portable")?;
    if !(60..=PORTABLE_LIMIT).contains(&(file.len() as u64)) || !file.starts_with(b"HNP1") {
        return Err("portable");
    }
    let key = portable_key(pass, &file[4..20])?;
    let plain = Zeroizing::new(
        XChaCha20Poly1305::new((&*key).into())
            .decrypt(
                XNonce::from_slice(&file[20..44]),
                Payload {
                    msg: &file[44..],
                    aad: b"HNP1",
                },
            )
            .map_err(|_| "portable")?,
    );
    let mut d: Data = serde_json::from_slice(&plain).map_err(|_| "portable")?;
    d.prefs.validate()?;
    for (p, _) in d.presets.values() {
        p.validate()?;
    }
    for url in d.feeds.values() {
        crate::model::canonical_url(url)?;
    }
    let mut ids = std::collections::HashSet::new();
    if d.next == u64::MAX {
        return Err("portable");
    }
    for e in &mut d.entries {
        if e.id == 0 || e.id > d.next || !ids.insert(e.id) {
            return Err("portable");
        }
        e.profile = e.profile.clone().validate()?;
    }
    d.migrate_groups()?;
    d.normalize();
    Ok(d)
}

#[cfg(test)]
mod rotation {
    use super::*;
    #[test]
    fn keep_last_days() {
        let dir = std::env::temp_dir().join(format!("hn-rotate-{}", std::process::id()));
        let mut v = Vault::open(dir.clone()).unwrap();
        let mut d = Data::default();
        v.load(&mut d).unwrap();
        v.daily(&d).unwrap();
        assert!(v.snapshots().unwrap().is_empty());
        d.prefs.backup_days = 2;
        v.checkpoint(&d).unwrap();
        for day in [1, 2, 2, 3] {
            d.prefs.port += 1;
            v.snapshot_on(&d, day).unwrap();
        }
        assert_eq!(v.snapshots().unwrap(), [3, 2]);
        assert_eq!(v.restore_day(2).unwrap().prefs.port, d.prefs.port - 2);
        assert_eq!(v.restore().unwrap().prefs.port, d.prefs.port - 4);
        drop(v);
        fs::remove_dir_all(dir).unwrap();
    }
}
