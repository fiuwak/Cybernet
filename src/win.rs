//! Windows-only process containment and a per-user WinINet proxy lease.
use crate::Result;
use std::{
    os::windows::io::{AsRawHandle, FromRawHandle, OwnedHandle},
    ptr::{null, null_mut},
    sync::OnceLock,
};
use windows_sys::{
    Win32::{
        Foundation::ERROR_FILE_NOT_FOUND,
        Networking::WinInet::{
            INTERNET_OPTION_REFRESH, INTERNET_OPTION_SETTINGS_CHANGED, InternetSetOptionW,
        },
        System::{JobObjects::*, Registry::*},
    },
    core::w,
};

// The app group does not impose resource limits or kill its members. Only the
// explicitly selected workers join it, so opening a website or a file from Qt
// cannot put the user's browser or file manager into the CyberNet group.
static APP_GROUP: OnceLock<OwnedHandle> = OnceLock::new();
static CHILDREN: OnceLock<OwnedHandle> = OnceLock::new();

fn job_with_flag(flag: JOB_OBJECT_LIMIT) -> Result<OwnedHandle> {
    // SAFETY: the unnamed job is non-inheritable. OwnedHandle owns the single
    // returned handle. The limit buffer stays valid for the synchronous call.
    unsafe {
        let handle = CreateJobObjectW(null(), null());
        if handle.is_null() {
            return Err("core");
        }
        let job = OwnedHandle::from_raw_handle(handle);
        let mut limits = JOBOBJECT_EXTENDED_LIMIT_INFORMATION::default();
        limits.BasicLimitInformation.LimitFlags = flag;
        if SetInformationJobObject(
            handle,
            JobObjectExtendedLimitInformation,
            (&raw const limits).cast(),
            std::mem::size_of_val(&limits) as u32,
        ) == 0
        {
            return Err("core");
        }
        Ok(job)
    }
}

/// Set up the optional outer group once on the GUI process before the worker
/// threads start. A restrictive host job must not prevent VPN startup.
pub fn init_app_group() {
    use windows_sys::Win32::System::Threading::GetCurrentProcess;
    if APP_GROUP.get().is_none()
        && let Ok(job) = job_with_flag(JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK)
    {
        // SAFETY: both the process pseudo-handle and the new job are live.
        if unsafe { AssignProcessToJobObject(job.as_raw_handle(), GetCurrentProcess()) } != 0 {
            let _ = APP_GROUP.set(job);
        }
    }
}

pub fn group_child(child: &std::process::Child) {
    if let Some(job) = APP_GROUP.get() {
        // SAFETY: both handles are borrowed. A short-lived worker might
        // already be gone. Grouping is separate from required containment.
        unsafe { AssignProcessToJobObject(job.as_raw_handle(), child.as_raw_handle()) };
    }
}

// Read-only membership check for the on-demand Qt process viewer.
#[unsafe(no_mangle)]
pub extern "C" fn cybernet_group_member(pid: u32) -> i32 {
    use windows_sys::Win32::System::Threading::{OpenProcess, PROCESS_QUERY_INFORMATION};
    let Some(job) = APP_GROUP.get() else {
        return -1;
    };
    // SAFETY: request query access only. Close the private handle on return.
    unsafe {
        let handle = OpenProcess(PROCESS_QUERY_INFORMATION, 0, pid);
        if handle.is_null() {
            return -1;
        }
        let process = OwnedHandle::from_raw_handle(handle);
        let mut member = 0;
        if IsProcessInJob(process.as_raw_handle(), job.as_raw_handle(), &mut member) == 0 {
            return -1;
        }
        member
    }
}

pub fn attach(child: &std::process::Child) -> Result<()> {
    // Keep this mandatory, nested kill-on-close job separate from the GUI.
    // The proxy lease must survive long enough to restore Windows settings.
    if CHILDREN.get().is_none() {
        let _ = CHILDREN.set(job_with_flag(JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE)?);
    }
    let job = CHILDREN.get().ok_or("core")?;
    // SAFETY: the job and child are alive, and no config was sent yet.
    if unsafe { AssignProcessToJobObject(job.as_raw_handle(), child.as_raw_handle()) } == 0 {
        return Err("core");
    }
    Ok(())
}

const PATH: *const u16 = w!("Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings");
fn read(name: *const u16, flags: u32) -> Result<Option<Vec<u8>>> {
    let mut buf = vec![0u8; 8192];
    let mut len = buf.len() as u32;
    // SAFETY: names are NUL-terminated static strings. The OS receives the exact capacity.
    let err = unsafe {
        RegGetValueW(
            HKEY_CURRENT_USER,
            PATH,
            name,
            flags,
            null_mut(),
            buf.as_mut_ptr().cast(),
            &mut len,
        )
    };
    if err == ERROR_FILE_NOT_FOUND {
        return Ok(None);
    }
    if err != 0 {
        return Err("proxy");
    }
    buf.truncate(len as usize);
    Ok(Some(buf))
}
fn write(name: *const u16, kind: u32, data: Option<&[u8]>) -> Result<()> {
    // SAFETY: names and value bytes stay alive for each synchronous registry operation.
    let err = unsafe {
        if let Some(d) = data {
            RegSetKeyValueW(
                HKEY_CURRENT_USER,
                PATH,
                name,
                kind,
                d.as_ptr().cast(),
                d.len() as u32,
            )
        } else {
            RegDeleteKeyValueW(HKEY_CURRENT_USER, PATH, name)
        }
    };
    if err == 0 { Ok(()) } else { Err("proxy") }
}
fn refresh() {
    // SAFETY: these two notifications take null buffers and have no output.
    unsafe {
        InternetSetOptionW(null(), INTERNET_OPTION_SETTINGS_CHANGED, null(), 0);
        InternetSetOptionW(null(), INTERNET_OPTION_REFRESH, null(), 0);
    }
}
pub struct ProxyLease {
    old: Option<Vec<u8>>,
    enabled: Option<Vec<u8>>,
    server: Vec<u8>,
}
impl ProxyLease {
    pub fn acquire(port: u16) -> Result<Self> {
        let enabled = read(w!("ProxyEnable"), RRF_RT_REG_DWORD)?;
        if port < 1024
            || enabled.as_deref().is_some_and(|v| v != 0u32.to_le_bytes())
            || read(w!("AutoConfigURL"), RRF_RT_REG_SZ)?.is_some_and(|x| x.len() > 2)
        {
            return Err("proxy");
        }
        let server = format!("127.0.0.1:{port}")
            .encode_utf16()
            .chain([0])
            .flat_map(u16::to_le_bytes)
            .collect::<Vec<_>>();
        let old = read(w!("ProxyServer"), RRF_RT_REG_SZ)?;
        let lease = Self {
            old,
            enabled,
            server,
        };
        write(w!("ProxyServer"), REG_SZ, Some(&lease.server))?;
        write(w!("ProxyEnable"), REG_DWORD, Some(&1u32.to_le_bytes()))?;
        refresh();
        Ok(lease)
    }
}
impl Drop for ProxyLease {
    fn drop(&mut self) {
        if read(w!("ProxyServer"), RRF_RT_REG_SZ).is_ok_and(|s| s.as_ref() == Some(&self.server)) {
            let _ = write(w!("ProxyEnable"), REG_DWORD, self.enabled.as_deref());
            let _ = write(w!("ProxyServer"), REG_SZ, self.old.as_deref());
            refresh();
        }
    }
}

pub fn elevated() -> Result<bool> {
    use windows_sys::Win32::Security::{
        GetTokenInformation, TOKEN_ELEVATION, TOKEN_QUERY, TokenElevation,
    };
    use windows_sys::Win32::System::Threading::{GetCurrentProcess, OpenProcessToken};
    // SAFETY: token is owned and closed after the query. Buffer and length are exact.
    unsafe {
        let mut raw = null_mut();
        if OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &mut raw) == 0 {
            return Err("tun_permission");
        }
        let token = OwnedHandle::from_raw_handle(raw);
        let mut value = TOKEN_ELEVATION::default();
        let mut len = 0;
        if GetTokenInformation(
            token.as_raw_handle(),
            TokenElevation,
            (&raw mut value).cast(),
            std::mem::size_of_val(&value) as u32,
            &mut len,
        ) == 0
        {
            return Err("tun_permission");
        }
        Ok(value.TokenIsElevated != 0)
    }
}
