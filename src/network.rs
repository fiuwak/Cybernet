use crate::{LIMIT, Result, model::Settings, profile::Profile, storage::random};
use base64::{Engine, engine::general_purpose::URL_SAFE_NO_PAD};
use serde_json::{Value, json};
#[cfg(unix)]
use std::os::unix::process::CommandExt;
#[cfg(windows)]
use std::os::windows::process::CommandExt;
use std::sync::atomic::{AtomicBool, Ordering};
use std::{
    io::{Read, Write},
    net::{IpAddr, TcpListener, TcpStream},
    process::{Child, Command, Stdio},
    thread,
    time::{Duration, Instant},
};

const IP_HOSTS: [&str; 2] = ["api64.ipify.org", "checkip.amazonaws.com"];

pub fn config(p: &Profile, s: &Settings, api: u16, secret: &str) -> Result<Value> {
    s.validate()?;
    if s.guard && p.server.parse::<IpAddr>().is_err() {
        return Err("guard_ip");
    }
    if let Some(e) = p.notice() {
        return Err(e);
    }
    if crate::listeners::loops(&p.server, p.port, s) {
        return Err("loop");
    }
    // A reversible TUN preset. Never relax strict routing or certificate validation.
    let recovery = s.tun && s.tun_recovery;
    let mut servers = vec![json!({"type":"local","tag":"bootstrap"})];
    if recovery && !s.guard {
        servers[0] = json!({"type":"https","tag":"bootstrap","server":"8.8.8.8","tls":{"enabled":true,"server_name":"dns.google","insecure":false}});
    } else if s.secure_boot {
        servers[0] = json!({"type":s.dns,"tag":"bootstrap","server":s.resolver,"tls":{"enabled":true,"server_name":s.resolver,"insecure":false}});
    }
    let mut final_dns = "bootstrap";
    if recovery {
        servers.push(json!({"type":"https","tag":"remote","server":"8.8.8.8","detour":"vpn","tls":{"enabled":true,"server_name":"dns.google","insecure":false}}));
        final_dns = "remote";
    } else if s.dns != "local" {
        let mut d = json!({"type":s.dns,"tag":"remote","server":s.resolver,"detour":"vpn"});
        if matches!(s.dns.as_str(), "tls" | "https" | "quic") {
            d["tls"] = json!({"enabled":true,"server_name":s.resolver,"insecure":false})
        }
        servers.push(d);
        final_dns = "remote";
    }
    let mut inbounds =
        vec![json!({"type":"mixed","tag":"mixed","listen":"127.0.0.1","listen_port":s.port})];
    let mut rules = vec![];
    if s.tun {
        inbounds.push(json!({"type":"tun","tag":"tun-in","interface_name":"hn0","address":["172.29.0.1/30","fdfe:dcba:9876::1/126"],"mtu":if recovery{1280}else{s.mtu},"auto_route":true,"strict_route":s.strict,"stack":if recovery{"mixed"}else{s.stack.as_str()},"dns_mode":"hijack"}));
        rules.push(json!({"port":53,"action":"hijack-dns"}));
        rules.push(json!({"action":"sniff"}));
        rules.push(json!({"protocol":"dns","action":"hijack-dns"}));
    }
    if !s.ipv6 {
        rules.push(json!({"ip_version":6,"action":"reject"}))
    }
    if !s.udp {
        rules.push(json!({"network":"udp","action":"reject"}))
    }
    if s.block_quic {
        rules.push(json!({"network":"udp","port":443,"action":"reject"}));
    }
    let ports = s.denied_ports()?;
    if !ports.is_empty() {
        rules.push(json!({"port":ports,"action":"reject"}));
    }
    // Keep diagnostic HTTPS requests on the VPN even with domain bypass rules.
    rules.push(json!({"inbound":"mixed","domain":IP_HOSTS,"port":443,"outbound":"vpn"}));
    let mut dns_rules = crate::policy::apply(s, &mut rules)?;
    if s.fakeip && !recovery {
        servers.push(json!({"type":"fakeip","tag":"fake","inet4_range":s.fake_range}));
        let except = crate::policy::domains(&s.fake_except)?;
        if !except.is_empty() {
            dns_rules.push(json!({"domain_suffix":except,"server":final_dns}))
        }
        dns_rules.push(json!({"query_type":"A","server":"fake"}));
    }
    if s.ttl > 0 {
        dns_rules.insert(0, json!({"action":"route-options","rewrite_ttl":s.ttl}));
    }
    if s.tun && !s.bypass_apps.trim().is_empty() {
        let names: Vec<_> = s.bypass_apps.split_whitespace().collect();
        rules.push(json!({"inbound":"tun-in","process_name":names,"outbound":"direct"}));
    }
    if s.lan {
        rules.push(json!({"ip_is_private":true,"outbound":"direct"}))
    }
    let (ips, domains): (Vec<_>, Vec<_>) =
        s.rules.split_whitespace().partition(|x| x.contains('/'));
    if !ips.is_empty() {
        rules.push(json!({"ip_cidr":ips,"outbound":"direct"}))
    }
    if !domains.is_empty() {
        rules.push(json!({"domain_suffix":domains,"outbound":"direct"}))
    }
    let default_direct = if s.split_sites {
        s.sites_only
    } else {
        s.direct_default
    };
    let mut c = json!({"log":{"disabled":true},"dns":{"rules":dns_rules,"servers":servers,"final":final_dns,"disable_cache":!s.cache,"strategy":if s.ipv6{"prefer_ipv4"}else{"ipv4_only"}},"inbounds":inbounds,"outbounds":[{"type":"direct","tag":"direct"}],"route":{"auto_detect_interface":s.tun,"default_domain_resolver":"bootstrap","rules":rules,"final":if default_direct{"direct"}else{"vpn"}},"experimental":{"clash_api":{"external_controller":format!("127.0.0.1:{api}"),"secret":secret}}});
    crate::policy::local_records(s, &mut c)?;
    if s.split_sites && s.tun {
        c["dns"]["reverse_mapping"] = json!(true);
    }
    if s.filtering
        && let Some(file) = crate::filters::database(&s.lists)
    {
        if !file.is_file() {
            return Err("filter_missing");
        }
        c["route"]["rule_set"] =
            json!([{"type":"local","format":"source","tag":"filters","path":file}]);
    }
    if p.kind == "wireguard" {
        c["endpoints"] = json!([p.outbound()])
    } else {
        c["outbounds"] = json!([p.outbound(),{"type":"direct","tag":"direct"}])
    }
    Ok(c)
}
fn logged(v: &mut Value, enabled: bool) -> Result<(Child, crate::journal::Journal)> {
    if enabled {
        v["log"] = json!({"level":"debug","output":"stderr"});
    }
    let mut child = launch(v, false)?;
    if !enabled {
        return Ok((child, Default::default()));
    }
    let journal = child
        .stderr
        .take()
        .ok_or("core")
        .and_then(|pipe| crate::journal::Journal::read(pipe, v));
    match journal {
        Ok(j) => Ok((child, j)),
        Err(e) => {
            let _ = child.kill();
            let _ = child.wait();
            Err(e)
        }
    }
}
fn launch(config: &Value, check: bool) -> Result<Child> {
    #[cfg(unix)]
    let mut cmd = Command::new("sing-box");
    #[cfg(windows)]
    let mut cmd = {
        let bin = std::env::current_exe().map_err(|_| "missing")?;
        let mut path = bin.with_file_name("sing-box.exe");
        if !path.is_file()
            && bin
                .parent()
                .and_then(|d| d.file_name())
                .is_some_and(|s| s == "deps" || s == "examples")
        {
            path = bin
                .parent()
                .and_then(|d| d.parent())
                .ok_or("missing")?
                .join("sing-box.exe");
        }
        let mut c = Command::new(path);
        c.creation_flags(0x08000000);
        c
    };
    cmd.args([if check { "check" } else { "run" }, "-c", "stdin"])
        .stdin(Stdio::piped())
        .stdout(Stdio::null())
        .stderr(if !check && config["log"]["level"] == "debug" {
            Stdio::piped()
        } else {
            Stdio::null()
        });
    #[cfg(unix)]
    let parent = std::process::id();
    // SAFETY: Linux pre-exec only uses prctl/getppid and a constant errno. No allocations or locks.
    #[cfg(unix)]
    unsafe {
        cmd.pre_exec(move || {
            if libc::prctl(libc::PR_SET_PDEATHSIG, libc::SIGTERM) != 0
                || libc::getppid() as u32 != parent
            {
                return Err(std::io::Error::from_raw_os_error(libc::ECHILD));
            }
            Ok(())
        });
    }
    let mut child = cmd.spawn().map_err(|_| "missing")?;
    #[cfg(windows)]
    crate::win::group_child(&child);
    #[cfg(windows)]
    if crate::win::attach(&child).is_err() {
        let _ = child.kill();
        let _ = child.wait();
        return Err("core");
    }
    if serde_json::to_writer(child.stdin.take().ok_or("core")?, config).is_err() {
        let _ = child.kill();
        let _ = child.wait();
        return Err("core");
    }
    Ok(child)
}
pub fn check(v: &Value) -> Result<()> {
    if launch(v, true)?.wait().is_ok_and(|s| s.success()) {
        Ok(())
    } else {
        Err("invalid")
    }
}
pub fn validate_profiles(profiles: &[Profile]) -> Result<()> {
    let mut out = vec![];
    let mut wg = vec![];
    for (i, p) in profiles.iter().enumerate() {
        let mut v = p.outbound();
        v["tag"] = json!(format!("test{i}"));
        if p.kind == "wireguard" {
            wg.push(v)
        } else {
            out.push(v)
        }
    }
    check(
        &json!({"outbounds":out,"endpoints":wg,"dns":{"servers":[{"type":"local","tag":"sys"}]},"route":{"default_domain_resolver":"sys"}}),
    )
}
// One core check for a healthy batch. Split only rejected chunks to isolate
// individual core errors without dropping the other valid profiles.
pub fn checked_import(input: &str) -> Result<crate::profile::Batch> {
    fn isolate(slice: &[Profile], valid: &mut [bool]) -> Result<()> {
        match validate_profiles(slice) {
            Ok(()) => Ok(()),
            Err("invalid") if slice.len() == 1 => {
                valid[0] = false;
                Ok(())
            }
            Err("invalid") => {
                let mid = slice.len() / 2;
                isolate(&slice[..mid], &mut valid[..mid])?;
                isolate(&slice[mid..], &mut valid[mid..])
            }
            Err(e) => Err(e),
        }
    }
    let mut batch = crate::profile::parse_batch(input)?;
    let mut valid = vec![true; batch.profiles.len()];
    for (profiles, flags) in batch.profiles.chunks(256).zip(valid.chunks_mut(256)) {
        isolate(profiles, flags)?;
    }
    let mut flags = valid.into_iter();
    let before = batch.profiles.len();
    batch.profiles.retain(|_| flags.next().unwrap_or(false));
    if before != batch.profiles.len() {
        batch.errors += before - batch.profiles.len();
        batch.reason.get_or_insert("invalid");
    }
    Ok(batch)
}
fn pause_rules(v: &mut Value) -> bool {
    // Only the paired DNS + route filters generated by policy::apply are pausable.
    let mut count = 0;
    for area in ["dns", "route"] {
        let mut seen = 0;
        for r in v[area]["rules"].as_array_mut().into_iter().flatten() {
            if area == "route" && seen == count {
                break;
            }
            if r["action"] != "reject"
                || (r.get("domain_suffix").is_none()
                    && r.get("rule_set").is_none()
                    && r["type"] != "logical")
            {
                continue;
            }
            if r["type"] != "logical" {
                let mut condition = r.take();
                condition.as_object_mut().unwrap().remove("action");
                *r = json!({"type":"logical","mode":"and","rules":[condition],"action":"reject"});
            }
            r["rules"]
                .as_array_mut()
                .unwrap()
                .push(json!({"clash_mode":"paused","invert":true}));
            seen += 1;
        }
        if area == "dns" {
            count = seen
        }
    }
    count != 0
}
pub struct Session {
    can_pause: bool,
    pub paused_until: Option<std::time::SystemTime>,
    pub journal: crate::journal::Journal,
    proxy: Option<crate::platform::Proxy>,
    child: Child,
    pub pool: bool,
    api: u16,
    key: String,
    pub started: Instant,
    pub last: (u64, u64, Instant),
}
pub fn attach_targets(
    config: &mut Value,
    s: &Settings,
    entries: &[crate::model::Entry],
) -> Result<()> {
    let mut seen = std::collections::BTreeSet::new();
    for rule in s
        .routes
        .iter()
        .filter(|r| r.enabled && r.action.contains(':'))
    {
        if !seen.insert(&rule.action) {
            continue;
        }
        let (kind, id) = rule.action.split_once(':').ok_or("target")?;
        if kind == "auto" {
            let mut tags = vec![];
            for entry in entries
                .iter()
                .filter(|e| !e.excluded && e.group == id && e.profile.notice().is_none())
            {
                if entry.profile.kind == "wireguard" {
                    return Err("target");
                }
                if crate::listeners::loops(&entry.profile.server, entry.profile.port, s) {
                    return Err("loop");
                }
                let tag = format!("probe:{}", entry.id);
                let mut out = entry.profile.outbound();
                out["tag"] = json!(tag);
                config["outbounds"]
                    .as_array_mut()
                    .ok_or("target")?
                    .push(out);
                tags.push(tag);
            }
            if tags.is_empty() {
                return Err("target");
            }
            config["outbounds"].as_array_mut().ok_or("target")?.push(json!({"type":"urltest","tag":rule.action,"outbounds":tags,"url":"https://www.gstatic.com/generate_204","interval":"5m","tolerance":80,"interrupt_exist_connections":false}));
            continue;
        }
        let e = entries
            .iter()
            .filter(|e| match kind {
                "server" => Some(e.id) == id.parse::<u64>().ok(),
                "group" => !e.excluded && e.group == id,
                _ => false,
            })
            .filter(|e| e.profile.notice().is_none())
            .min_by_key(|e| e.ping.filter(|t| *t >= 0).unwrap_or(i64::MAX))
            .ok_or("target")?;
        if crate::listeners::loops(&e.profile.server, e.profile.port, s) {
            return Err("loop");
        }
        let mut out = e.profile.outbound();
        out["tag"] = json!(rule.action);
        let section = if e.profile.kind == "wireguard" {
            "endpoints"
        } else {
            "outbounds"
        };
        if config[section].is_null() {
            config[section] = json!([])
        }
        config[section].as_array_mut().ok_or("target")?.push(out);
    }
    Ok(())
}
impl Session {
    pub fn start(p: &Profile, s: &Settings) -> Result<Self> {
        Self::open(p, s, None, &[], 0)
    }
    pub fn routed(p: &Profile, s: &Settings, entries: &[crate::model::Entry]) -> Result<Self> {
        Self::open(p, s, None, entries, 0)
    }
    pub fn from_data(d: &crate::model::Data) -> Result<Self> {
        Self::open(
            &d.current()?.profile,
            &d.prefs,
            None,
            &d.entries,
            d.selected,
        )
    }
    fn open(
        p: &Profile,
        s: &Settings,
        cancel: Option<&AtomicBool>,
        entries: &[crate::model::Entry],
        selected: u64,
    ) -> Result<Self> {
        let key = URL_SAFE_NO_PAD.encode(random::<24>()?);
        let bind = |port: u16| TcpListener::bind(("127.0.0.1", port)).map_err(|_| "port");
        let proxy = bind(s.port)?;
        let tmp = bind(0)?;
        let api = tmp.local_addr().map_err(|_| "port")?.port();
        let mut v = config(p, s, api, &key)?;
        let can_pause = s.filtering && pause_rules(&mut v);
        attach_targets(&mut v, s, entries)?;
        crate::chain::attach(&mut v, s, entries, p)?;
        let pool = selected != 0 && crate::standby::attach(&mut v, s, entries, selected)?;
        if cancel.is_none() {
            crate::listeners::attach(&mut v, s, entries)?;
        }
        if cancel.is_some() {
            v["route"]["auto_detect_interface"] = json!(true);
            v["outbounds"]
                .as_array_mut()
                .ok_or("core")?
                .retain(|o| o["tag"] != "direct");
        }
        #[cfg(windows)]
        if s.tun && !crate::win::elevated()? {
            return Err("tun_permission");
        }
        // Run validates its own configuration. Avoid a second process for each probe.
        if cancel.is_none() {
            check(&v)?;
        }
        #[cfg(unix)]
        if s.tun && !std::path::Path::new("/dev/net/tun").exists() {
            return Err("tun");
        }
        drop((proxy, tmp));
        let (child, journal) = logged(&mut v, cancel.is_none() && s.filtering && s.block_journal)?;
        let now = Instant::now();
        let mut session = Self {
            can_pause,
            paused_until: None,
            journal,
            pool,
            proxy: None,
            child,
            api,
            key,
            started: now,
            last: (0, 0, now),
        };
        for _ in 0..100 {
            if cancel.is_some_and(|c| {
                c.load(Ordering::Relaxed) || now.elapsed() >= Duration::from_secs(3)
            }) {
                return Err("core");
            }
            thread::sleep(Duration::from_millis(
                if cancel.is_some() && now.elapsed() < Duration::from_millis(100) {
                    10
                } else {
                    30
                },
            ));
            if !session.alive() {
                return Err(if s.tun { "tun" } else { "core" });
            }
            if session.counters().is_ok() && socks_ready(s.port) && session.alive() {
                if s.system_proxy {
                    session.proxy = Some(crate::platform::Proxy::start(s.port)?)
                }
                return Ok(session);
            }
        }
        Err(if s.tun { "tun" } else { "core" })
    }
    pub fn alive(&mut self) -> bool {
        matches!(self.child.try_wait(), Ok(None))
    }
    pub fn dns_probe(&self) -> impl FnOnce() -> bool + Send + 'static {
        let api = self.api;
        let key = self.key.clone();
        let pending = local(api).ok();
        move || {
            let query = || -> Option<Value> {
                let mut socket = pending?;
                socket.set_read_timeout(Some(Duration::from_secs(5))).ok()?;
                write!(socket,"GET /dns/query?name=www.microsoft.com&type=A HTTP/1.0\r\nHost: 127.0.0.1:{api}\r\nAuthorization: Bearer {key}\r\nConnection: close\r\n\r\n").ok()?;
                let mut reply = String::new();
                socket.take(65536).read_to_string(&mut reply).ok()?;
                serde_json::from_str(reply.split_once("\r\n\r\n")?.1).ok()
            };
            query().is_some_and(|v| {
                v["Status"] == 0 && v["Answer"].as_array().is_some_and(|a| !a.is_empty())
            })
        }
    }
    pub fn pause_filter(&mut self, seconds: u64) -> Result<()> {
        if !self.can_pause || !matches!(seconds, 0 | 300 | 900 | 3600 | 86400) {
            return Err("filter_unavailable");
        }
        let mode = if seconds == 0 { "Rule" } else { "paused" };
        let body = json!({"mode":mode}).to_string();
        let mut tcp = local(self.api)?;
        write!(tcp,"PATCH /configs HTTP/1.0\r\nHost: 127.0.0.1:{}\r\nAuthorization: Bearer {}\r\nContent-Type: application/json\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{}",self.api,self.key,body.len(),body).map_err(|_|"stats")?;
        if seconds != 0 {
            self.paused_until = Some(std::time::SystemTime::now() + Duration::from_secs(seconds));
        }
        let mut status = [0; 12];
        tcp.read_exact(&mut status).map_err(|_| "stats")?;
        if &status[8..] != b" 204" || self.query("configs")?["mode"] != mode {
            return Err("filter_unavailable");
        }
        if seconds == 0 {
            self.paused_until = None;
        }
        Ok(())
    }
    fn snapshot(&self) -> Result<Value> {
        self.query("connections")
    }
    fn query(&self, path: &str) -> Result<Value> {
        let mut tcp = local(self.api)?;
        write!(tcp,"GET /{path} HTTP/1.0\r\nHost: 127.0.0.1:{}\r\nAuthorization: Bearer {}\r\nConnection: close\r\n\r\n",self.api,self.key).map_err(|_|"stats")?;
        let mut r = String::new();
        tcp.take(4 * 1024 * 1024)
            .read_to_string(&mut r)
            .map_err(|_| "stats")?;
        let (headers, body) = r.split_once("\r\n\r\n").ok_or("stats")?;
        if !headers.starts_with("HTTP/1.0 200") && !headers.starts_with("HTTP/1.1 200") {
            return Err("stats");
        }
        serde_json::from_str(body).map_err(|_| "stats")
    }
    pub fn close_connection(&self, id: &str) -> Result<()> {
        if id.len() != 36
            || !id.bytes().enumerate().all(|(i, b)| {
                if matches!(i, 8 | 13 | 18 | 23) {
                    b == b'-'
                } else {
                    b.is_ascii_hexdigit()
                }
            })
        {
            return Err("format");
        }
        let mut tcp = local(self.api)?;
        write!(tcp,"DELETE /connections/{id} HTTP/1.0\r\nHost: 127.0.0.1:{}\r\nAuthorization: Bearer {}\r\nConnection: close\r\n\r\n",self.api,self.key).map_err(|_|"stats")?;
        let mut status = [0; 12];
        tcp.read_exact(&mut status).map_err(|_| "stats")?;
        if &status[8..] == b" 204" {
            Ok(())
        } else {
            Err("stats")
        }
    }
    pub fn monitor(&self) -> Result<Value> {
        let j = self.snapshot()?;
        let mut entries = Vec::new();
        for c in j["connections"].as_array().into_iter().flatten().take(2000) {
            let m = &c["metadata"];
            entries.push(json!([
                m["network"],
                m["host"],
                m["destinationIP"],
                m["destinationPort"],
                m["processPath"],
                c["chains"],
                c["rule"],
                c["download"],
                c["upload"],
                c["start"],
                c["id"],
                m["sourceIP"],
                m["sourcePort"],
                m["inboundName"]
            ]));
        }
        Ok(json!({"event":"monitor","rows":entries}))
    }
    pub fn counters(&self) -> Result<(u64, u64)> {
        let j = self.snapshot()?;
        Ok((
            j["downloadTotal"].as_u64().ok_or("stats")?,
            j["uploadTotal"].as_u64().ok_or("stats")?,
        ))
    }
    pub fn sample(&mut self) -> Result<Value> {
        let (down, up) = self.counters()?;
        let (a, b, t) = self.last;
        let secs = t.elapsed().as_secs_f64().max(0.001);
        self.last = (down, up, Instant::now());
        let pool_id = if self.pool {
            self.query("proxies/vpn").ok().and_then(|v| {
                v["now"]
                    .as_str()?
                    .strip_prefix("pool:")?
                    .parse::<u64>()
                    .ok()
            })
        } else {
            None
        };
        Ok(
            json!({"pool_id":pool_id,"down":down,"up":up,"rx":(down.saturating_sub(a) as f64/secs) as u64,"tx":(up.saturating_sub(b) as f64/secs) as u64,"seconds":self.started.elapsed().as_secs()}),
        )
    }
}
impl Drop for Session {
    fn drop(&mut self) {
        self.proxy = None;
        if self.alive() {
            // SAFETY: our unreaped child retains its PID until wait.
            #[cfg(unix)]
            unsafe {
                libc::kill(self.child.id() as i32, libc::SIGTERM);
            }
            #[cfg(unix)]
            for _ in 0..50 {
                if !self.alive() {
                    return;
                }
                thread::sleep(Duration::from_millis(20))
            }
            let _ = self.child.kill();
            let _ = self.child.wait();
        }
    }
}
fn local(port: u16) -> Result<TcpStream> {
    let d = Duration::from_millis(700);
    let t = TcpStream::connect_timeout(&([127, 0, 0, 1], port).into(), d).map_err(|_| "port")?;
    t.set_read_timeout(Some(d))
        .and_then(|_| t.set_write_timeout(Some(d)))
        .map_err(|_| "port")?;
    Ok(t)
}
fn socks_ready(port: u16) -> bool {
    if let Ok(mut t) = local(port) {
        let mut b = [0; 2];
        return t
            .write_all(&[5, 1, 0])
            .and_then(|_| t.read_exact(&mut b))
            .is_ok()
            && b == [5, 0];
    }
    false
}
fn curl() -> Result<Command> {
    #[cfg(unix)]
    let cmd = Command::new("/usr/bin/curl");
    #[cfg(windows)]
    let cmd = {
        let root = std::env::var_os("SystemRoot").ok_or("fetch")?;
        let mut c = Command::new(
            std::path::PathBuf::from(root)
                .join("System32")
                .join("curl.exe"),
        );
        c.creation_flags(0x08000000);
        c
    };
    Ok(cmd)
}

// Fresh core per profile: never reuse an established transport or modify system routing.
pub fn probe(profile: &Profile, settings: &Settings) -> i64 {
    probe_until_cancel(profile, settings, &AtomicBool::new(false), false)
}
pub fn probe_until_cancel(
    profile: &Profile,
    settings: &Settings,
    cancel: &AtomicBool,
    batch: bool,
) -> i64 {
    probe_chain(profile, settings, cancel, batch, &[])
}
pub fn probe_chain(
    profile: &Profile,
    settings: &Settings,
    cancel: &AtomicBool,
    batch: bool,
    hops: &[crate::model::Entry],
) -> i64 {
    measure(profile, settings, cancel, if batch { 3 } else { 6 }, hops)
        .unwrap_or_else(|e| if e == "response" { -1 } else { -3 })
}
fn measure(
    profile: &Profile,
    settings: &Settings,
    cancel: &AtomicBool,
    timeout: u64,
    hops: &[crate::model::Entry],
) -> Result<i64> {
    let port = TcpListener::bind(("127.0.0.1", 0))
        .and_then(|l| l.local_addr())
        .map_err(|_| "port")?
        .port();
    let isolated = Settings {
        listeners: vec![],
        split_sites: false,
        fakeip: false,
        app_mode: 0,
        guard: false,
        direct_default: false,
        filtering: false,
        routes: vec![],
        split_dns: String::new(),
        tun: false,
        system_proxy: false,
        lan: false,
        rules: String::new(),
        port,
        ..settings.clone()
    };
    let mut session = Session::open(profile, &isolated, Some(cancel), hops, 0)?;
    let mut child = curl()?
        .args([
            "-q",
            "--silent",
            "--proto",
            "=https",
            "--noproxy",
            "",
            "--proxy",
            &format!("socks5h://127.0.0.1:{port}"),
            "--max-time",
            &timeout.to_string(),
            "--max-filesize",
            "4096",
            "--output",
            if cfg!(windows) { "NUL" } else { "/dev/null" },
            "--write-out",
            "%{http_code} %{time_starttransfer}",
            "https://www.gstatic.com/generate_204",
        ])
        .stdin(Stdio::null())
        .stderr(Stdio::null())
        .stdout(Stdio::piped())
        .spawn()
        .map_err(|_| "fetch")?;
    #[cfg(windows)]
    crate::win::group_child(&child);
    let deadline = Instant::now() + Duration::from_secs(timeout + 1);
    loop {
        match child.try_wait() {
            Ok(Some(status)) => {
                if !status.success() || !session.alive() {
                    return Err("response");
                }
                let mut bytes = Vec::new();
                child
                    .stdout
                    .take()
                    .ok_or("fetch")?
                    .take(128)
                    .read_to_end(&mut bytes)
                    .map_err(|_| "fetch")?;
                return parse_delay(&bytes);
            }
            Ok(None)
                if !cancel.load(Ordering::Relaxed)
                    && Instant::now() < deadline
                    && session.alive() =>
            {
                thread::sleep(Duration::from_millis(15))
            }
            _ => {
                let _ = child.kill();
                let _ = child.wait();
                return Err("response");
            }
        }
    }
}
fn parse_delay(bytes: &[u8]) -> Result<i64> {
    let seconds = std::str::from_utf8(bytes)
        .ok()
        .and_then(|s| s.strip_prefix("204 "))
        .and_then(|s| s.parse::<f64>().ok())
        .filter(|s| s.is_finite() && *s > 0.0)
        .ok_or("response")?;
    Ok((seconds * 1000.).ceil() as i64)
}
fn fetch(
    url: &str,
    ua: &str,
    device: Option<&str>,
) -> Result<(String, Option<String>, crate::subscription::Usage)> {
    download_body(url, ua, device, LIMIT)
}
pub fn validate_url(url: &str) -> Result<()> {
    let u = url::Url::parse(url).map_err(|_| "url")?;
    if u.scheme() != "https"
        || !u.username().is_empty()
        || u.password().is_some()
        || url
            .chars()
            .any(|c| c.is_control() || matches!(c, '"' | '\\'))
        || url.len() > 8192
    {
        return Err("url");
    }
    Ok(())
}
pub fn download_body(
    url: &str,
    ua: &str,
    device: Option<&str>,
    limit: usize,
) -> Result<(String, Option<String>, crate::subscription::Usage)> {
    validate_url(url)?;
    let mut cmd = curl()?;
    cmd.args([
        "-q",
        "--silent",
        "--globoff",
        "--include",
        "--suppress-connect-headers",
        "--proto",
        "=https",
        "--max-filesize",
        &limit.to_string(),
        "--max-time",
        if limit > LIMIT { "90" } else { "15" },
        "--connect-timeout",
        "6",
        "--user-agent",
        ua,
        "--config",
        "-",
    ]);
    let mut child = cmd
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::null())
        .spawn()
        .map_err(|_| "fetch")?;
    #[cfg(windows)]
    crate::win::group_child(&child);
    let mut pipe = child.stdin.take().ok_or("fetch")?;
    let sent = (|| -> std::io::Result<()> {
        if let Some(id) = device {
            writeln!(pipe, "header = \"X-HWID: {id}\"")?;
            writeln!(
                pipe,
                "header = \"X-Device-OS: {}\"",
                if cfg!(windows) { "Windows" } else { "Linux" }
            )?;
            writeln!(pipe, "header = \"X-Device-Model: Desktop\"")?;
        }
        writeln!(pipe, "url = \"{url}\"")
    })();
    drop(pipe);
    let mut bytes = Vec::new();
    let ok = child
        .stdout
        .take()
        .ok_or("fetch")?
        .take((limit + 65537) as u64)
        .read_to_end(&mut bytes)
        .is_ok();
    if !child.wait().is_ok_and(|s| s.success()) || sent.is_err() || !ok {
        return Err("fetch");
    }
    response(&bytes, limit)
}

fn response(
    mut bytes: &[u8],
    limit: usize,
) -> Result<(String, Option<String>, crate::subscription::Usage)> {
    let mut remaining = 65536usize;
    loop {
        let n = bytes
            .windows(4)
            .position(|s| s == b"\r\n\r\n")
            .ok_or("fetch")?;
        remaining = remaining.checked_sub(n + 4).ok_or("fetch")?;
        let headers = String::from_utf8_lossy(&bytes[..n]);
        bytes = &bytes[n + 4..];
        let mut lines = headers.lines();
        let status = lines
            .next()
            .filter(|s| s.starts_with("HTTP/"))
            .and_then(|line| line.split_ascii_whitespace().nth(1))
            .ok_or("fetch")?;
        if status.starts_with('1') {
            continue;
        }
        let flag = |name: &str| {
            headers.lines().any(|l| {
                l.split_once(':').is_some_and(|(k, v)| {
                    k.eq_ignore_ascii_case(name) && v.trim().eq_ignore_ascii_case("true")
                })
            })
        };
        if flag("x-hwid-max-devices-reached") || flag("x-hwid-limit") {
            return Err("device_limit");
        }
        if flag("x-hwid-not-supported") {
            return Err("device_required");
        }
        if status != "200" || bytes.len() > limit {
            return Err("fetch");
        }
        let title = headers.lines().find_map(|line| {
            let (k, v) = line.split_once(':')?;
            if k.eq_ignore_ascii_case("profile-title") {
                crate::profile::provider_title(v)
            } else {
                None
            }
        });
        return Ok((
            String::from_utf8(bytes.to_vec()).map_err(|_| "fetch")?,
            title,
            crate::subscription::Usage::parse(&headers),
        ));
    }
}
fn ip_reply(bytes: &[u8]) -> Result<IpAddr> {
    let (body, status) = std::str::from_utf8(bytes)
        .map_err(|_| "ip_invalid")?
        .rsplit_once('\n')
        .ok_or("ip_invalid")?;
    if status != "200" {
        return Err("ip_http");
    }
    body.trim().parse().map_err(|_| "ip_invalid")
}
fn tls_error(code: i32, detail: &[u8]) -> &'static str {
    // Match only known Schannel status codes. Never forward raw curl diagnostics.
    let msg = String::from_utf8_lossy(detail).to_ascii_lowercase();
    for (needle, reason) in [
        ("0x80092013", "ip_revocation"),
        ("0x80092012", "ip_revocation"),
        ("0x800b010e", "ip_revocation"),
        ("0x800b010c", "ip_revoked"),
        ("0x80092010", "ip_revoked"),
        ("0x800b0101", "ip_date"),
        ("0x80090328", "ip_date"),
        ("certificate has expired", "ip_date"),
        ("0x800b010f", "ip_name"),
        ("0x80090322", "ip_name"),
        ("no alternative certificate", "ip_name"),
        ("0x800b0109", "ip_trust"),
        ("0x80090325", "ip_trust"),
        ("self-signed certificate", "ip_trust"),
        ("0x80090326", "ip_handshake"),
    ] {
        if msg.contains(needle) {
            return reason;
        }
    }
    match code {
        35 => "ip_handshake",
        77 => "ip_ca",
        91 => "ip_ocsp",
        _ => "ip_cert",
    }
}
fn ip_attempt(port: u16, host: &str, compat: bool) -> Result<IpAddr> {
    let mut cmd = curl().map_err(|_| "ip_curl")?;
    cmd.args(["-q", "--silent", "--show-error"]);
    if compat {
        cmd.args(["--tlsv1.2", "--tls-max", "1.2"]);
    }
    cmd.args([
        "--proto",
        "=https",
        "--http1.1",
        "--noproxy",
        "",
        "--proxy",
        &format!("socks5h://127.0.0.1:{port}"),
        "--connect-timeout",
        "4",
        "--max-time",
        "6",
        "--max-filesize",
        "1024",
        "--write-out",
        "\n%{http_code}",
        &format!("https://{host}/"),
    ])
    .stdin(Stdio::null())
    .stderr(Stdio::piped());
    #[cfg(unix)]
    let output = cmd.output().map_err(|_| "ip_curl")?;
    #[cfg(windows)]
    let output = {
        let child = cmd.stdout(Stdio::piped()).spawn().map_err(|_| "ip_curl")?;
        crate::win::group_child(&child);
        child.wait_with_output().map_err(|_| "ip_curl")?
    };
    match output.status.code() {
        Some(0) => ip_reply(&output.stdout),
        Some(28) => Err("ip_timeout"),
        Some(code @ (35 | 51 | 60 | 77 | 83 | 90 | 91)) => Err(tls_error(code, &output.stderr)),
        Some(7 | 97) => Err("ip_proxy"),
        Some(63) => Err("ip_invalid"),
        _ => Err("ip_network"),
    }
}
fn ip_from(port: u16, host: &str) -> Result<IpAddr> {
    match ip_attempt(port, host, false) {
        Err("ip_handshake") => ip_attempt(port, host, true),
        result => result,
    }
}
pub type IpResult = std::result::Result<IpAddr, (&'static str, Option<&'static str>)>;
pub fn ip_report(port: u16) -> IpResult {
    match ip_from(port, IP_HOSTS[0]) {
        Ok(addr) => Ok(addr),
        Err("ip_curl") => Err(("ip_curl", None)),
        Err(first) => ip_from(port, IP_HOSTS[1]).map_err(|second| (first, Some(second))),
    }
}
pub fn ip(port: u16) -> Result<IpAddr> {
    ip_report(port).map_err(|(first, last)| last.unwrap_or(first))
}
pub fn download(url: &str, agent: &str, device: Option<&str>) -> Result<crate::profile::Batch> {
    if device.is_some_and(|s| s.len() != 32 || !s.bytes().all(|b| b.is_ascii_hexdigit())) {
        return Err("storage");
    }
    let (body, title, usage) = fetch(url, agent, device)?;
    let mut batch = checked_import(&body)?;
    batch.title = title.or(batch.title);
    batch.usage = usage;
    Ok(batch)
}
pub fn subscribe(url: &str, agent: &str) -> Result<String> {
    fetch(url, agent, None).map(|r| r.0)
}
pub fn device_subscription(url: &str, agent: &str, device: &str) -> Result<String> {
    if device.len() != 32 || !device.bytes().all(|v| v.is_ascii_hexdigit()) {
        return Err("storage");
    }
    fetch(url, agent, Some(device)).map(|r| r.0)
}

pub struct LocalDns(Child, pub crate::journal::Journal);
impl Drop for LocalDns {
    fn drop(&mut self) {
        let _ = self.0.kill();
        let _ = self.0.wait();
    }
}
impl LocalDns {
    pub fn alive(&mut self) -> bool {
        matches!(self.0.try_wait(), Ok(None))
    }
    pub fn start(s: &Settings) -> Result<Self> {
        s.validate()?;
        if !s.filtering || !matches!(s.dns.as_str(), "https" | "tls" | "quic") || s.guard {
            return Err("dns_local");
        }
        let mut prefs = s.clone();
        prefs.split_dns.clear();
        prefs.routes.clear();
        prefs.app_mode = 0;
        let mut ignored = vec![];
        let mut rules = crate::policy::apply(&prefs, &mut ignored)?;
        if s.ttl > 0 {
            rules.insert(0, json!({"action":"route-options","rewrite_ttl":s.ttl}))
        }
        let mut v = json!({"log":{"disabled":true},
    "dns":{"rules":rules,"disable_cache":!s.cache,"servers":[{"type":s.dns,"tag":"secure","server":s.resolver,"tls":{"enabled":true,"server_name":s.resolver,"insecure":false}}],"final":"secure"},
    "inbounds":[{"type":"direct","tag":"resolver","listen":"127.0.0.1","listen_port":5354}],
    "route":{"default_domain_resolver":"secure","rules":[{"inbound":"resolver","action":"hijack-dns"}]}});
        crate::policy::local_records(s, &mut v)?;
        if let Some(file) = crate::filters::database(&s.lists) {
            if !file.is_file() {
                return Err("filter_missing");
            }
            v["route"]["rule_set"] =
                json!([{"type":"local","format":"source","tag":"filters","path":file}]);
        }
        check(&v)?;
        let (child, journal) = logged(&mut v, s.block_journal)?;
        let mut dns = Self(child, journal);
        for _ in 0..100 {
            thread::sleep(Duration::from_millis(30));
            if !dns.alive() {
                return Err("dns_local");
            }
            if std::net::TcpStream::connect(("127.0.0.1", 5354)).is_ok() {
                return Ok(dns);
            }
        }
        Err("dns_local")
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn windows_tls_status() {
        assert_eq!(tls_error(35, b"schannel 0x80092013"), "ip_revocation");
        assert_eq!(tls_error(60, b"0x800B010C"), "ip_revoked");
        assert_eq!(tls_error(35, b"0x80090325"), "ip_trust");
        assert_eq!(tls_error(60, b"0x800B010F"), "ip_name");
        assert_eq!(tls_error(35, b"handshake"), "ip_handshake");
        assert_eq!(tls_error(60, b""), "ip_cert");
    }
    #[test]
    fn ip_requires_success_and_plain_address() {
        assert_eq!(
            ip_reply(b"2001:db8::1\r\n\n200").unwrap().to_string(),
            "2001:db8::1"
        );
        assert_eq!(ip_reply(b"192.0.2.1\n403"), Err("ip_http"));
        assert_eq!(ip_reply(b"<html>blocked</html>\n200"), Err("ip_invalid"));
    }
    #[test]
    fn delay_requires_https_success() {
        assert_eq!(parse_delay(b"204 0.157300"), Ok(158));
        for v in ["200 0.001", "302 0.002", "204 0", "204 NaN", "000 0.1"] {
            assert!(parse_delay(v.as_bytes()).is_err());
        }
    }
    #[test]
    fn invalid_feed_schemes_are_rejected_before_io() {
        for url in [
            "file:///etc/hosts",
            "http://127.0.0.1",
            "https://u:p@localhost",
            "https://localhost/\n",
        ] {
            assert_eq!(subscribe(url, "test"), Err("url"));
        }
    }
    #[test]
    fn no_local_proxy_loop() {
        let p = crate::profile::parse("socks5://127.0.0.1:2080")
            .unwrap()
            .remove(0);
        assert_eq!(config(&p, &Settings::default(), 2081, "x"), Err("loop"));
    }
}
