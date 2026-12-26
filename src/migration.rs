// The old store remains a rollback copy. Never merge two existing vaults.
use crate::{Result, storage::Vault};
use std::{fs, path::Path};
fn copy_dir(src: &Path, dst: &Path) -> std::io::Result<()> {
    for file in fs::read_dir(src)? {
        let file = file?;
        let name = file.file_name();
        if name == "instance"
            || name == "vault.new"
            || file.path().extension().is_some_and(|x| x == "part")
        {
            continue;
        }
        let kind = file.file_type()?;
        #[cfg(windows)]
        {
            use std::os::windows::fs::MetadataExt;
            if file.metadata()?.file_attributes() & 0x400 != 0 {
                return Err(std::io::Error::other("reparse point"));
            }
        }
        let out = dst.join(name);
        if kind.is_dir() {
            fs::create_dir(&out)?;
            copy_dir(&file.path(), &out)?;
        } else if kind.is_file() {
            fs::copy(file.path(), &out)?;
            fs::OpenOptions::new().write(true).open(&out)?.sync_all()?;
        } else {
            return Err(std::io::Error::other("link"));
        }
    }
    Ok(())
}
pub fn migrate(old: &Path, new: &Path) -> Result<()> {
    if new.try_exists().map_err(|_| "storage")? || !old.try_exists().map_err(|_| "storage")? {
        return Ok(());
    }
    if old.is_symlink() || !old.is_dir() {
        return Err("storage");
    }
    let _lease = Vault::open(old.into())?;
    let staging = new.with_extension(format!("migrating-{}", std::process::id()));
    fs::create_dir(&staging).map_err(|_| "storage")?;
    if copy_dir(old, &staging)
        .and_then(|_| fs::rename(&staging, new))
        .is_err()
    {
        let _ = fs::remove_dir_all(staging);
        return Err("storage");
    }
    Ok(())
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn copy_once() {
        let root = std::env::temp_dir().join(format!("cn-migrate-{}", std::process::id()));
        let a = root.join("old");
        let b = root.join("new");
        fs::create_dir_all(a.join("filters")).unwrap();
        for name in ["vault", "device.seed", "vault.day.42", "filters/rules"] {
            fs::write(a.join(name), name).unwrap();
        }
        let lock = Vault::open(a.clone()).unwrap();
        assert!(migrate(&a, &b).is_err());
        drop(lock);
        migrate(&a, &b).unwrap();
        for name in ["vault", "device.seed", "vault.day.42", "filters/rules"] {
            assert_eq!(
                fs::read(a.join(name)).unwrap(),
                fs::read(b.join(name)).unwrap()
            );
        }
        fs::write(b.join("vault"), "new").unwrap();
        migrate(&a, &b).unwrap();
        assert_eq!(fs::read(b.join("vault")).unwrap(), b"new");
        fs::remove_dir_all(root).unwrap();
    }
}
