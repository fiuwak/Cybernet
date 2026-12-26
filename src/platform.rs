//! Optional GNOME proxy lease. The helper survives its parent long enough to
//! put back the keys it changed when the private pipe reaches EOF.
use crate::Result;
use std::{
    io::{self, BufRead, BufReader, Read, Write},
    process::{Child, Command, Stdio},
};
#[cfg(unix)]
const TOOL: &str = "/usr/bin/gsettings";
#[cfg(unix)]
fn setting(op: &str, schema: &str, key: &str, value: Option<&str>) -> Result<String> {
    let output = Command::new(TOOL)
        .args([op, schema, key])
        .args(value)
        .output()
        .map_err(|_| "proxy")?;
    if !output.status.success() {
        return Err("proxy");
    }
    Ok(String::from_utf8_lossy(&output.stdout).trim().to_owned())
}
pub struct Proxy(Child);
impl Drop for Proxy {
    fn drop(&mut self) {
        drop(self.0.stdin.take());
        let _ = self.0.wait();
    }
}
impl Proxy {
    pub fn start(port: u16) -> Result<Self> {
        let mut guard = Self(
            Command::new(std::env::current_exe().map_err(|_| "proxy")?)
                .arg("--proxy-lease")
                .arg(port.to_string())
                .stdin(Stdio::piped())
                .stdout(Stdio::piped())
                .stderr(Stdio::null())
                .spawn()
                .map_err(|_| "proxy")?,
        );
        #[cfg(windows)]
        crate::win::group_child(&guard.0);
        let mut line = String::new();
        BufReader::new(guard.0.stdout.take().ok_or("proxy")?)
            .read_line(&mut line)
            .map_err(|_| "proxy")?;
        if line.trim() == "ready" {
            Ok(guard)
        } else {
            Err("proxy")
        }
    }
}
#[cfg(unix)]
#[derive(Default)]
struct Lease(Vec<(String, String, String, String)>);
#[cfg(unix)]
impl Lease {
    fn set(&mut self, s: &str, k: &str, v: &str) -> Result<()> {
        let old = setting("get", s, k, None)?;
        if old != v {
            self.0.push((s.into(), k.into(), old, v.into()));
            setting("set", s, k, Some(v))?;
            if setting("get", s, k, None)? != v {
                return Err("proxy");
            }
        }
        Ok(())
    }
}
#[cfg(unix)]
impl Drop for Lease {
    fn drop(&mut self) {
        for (s, k, old, v) in self.0.iter().rev() {
            if setting("get", s, k, None).is_ok_and(|x| x == *v) {
                let _ = setting("set", s, k, Some(old));
            }
        }
    }
}
#[cfg(unix)]
pub fn serve(port: u16) -> Result<()> {
    let schema = "org.gnome.system.proxy";
    if port < 1024
        || setting("get", schema, "mode", None)? != "'none'"
        || setting(
            "get",
            "org.gnome.system.proxy.http",
            "use-authentication",
            None,
        )? != "false"
    {
        return Err("proxy");
    }
    let mut lease = Lease::default();
    for protocol in ["http", "https", "socks"] {
        let s = format!("{schema}.{protocol}");
        lease.set(&s, "host", "'127.0.0.1'")?;
        lease.set(&s, "port", &port.to_string())?;
    }
    lease.set(schema, "mode", "'manual'")?;
    io::stdout()
        .write_all(b"ready\n")
        .and_then(|_| io::stdout().flush())
        .map_err(|_| "proxy")?;
    let _ = io::stdin().read(&mut [0u8; 1]);
    Ok(())
}

#[cfg(windows)]
pub fn serve(port: u16) -> Result<()> {
    let _lease = crate::win::ProxyLease::acquire(port)?;
    io::stdout()
        .write_all(b"ready\n")
        .and_then(|_| io::stdout().flush())
        .map_err(|_| "proxy")?;
    let _ = io::stdin().read(&mut [0u8; 1]);
    Ok(())
}
