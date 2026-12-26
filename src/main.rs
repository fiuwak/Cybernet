#![cfg_attr(windows, windows_subsystem = "windows")]
#[cfg(unix)]
use std::{
    io::{BufRead, BufReader, Write},
    os::{fd::IntoRawFd, unix::net::UnixStream},
};
#[cfg(windows)]
static INPUT: std::sync::OnceLock<Sender<Event>> = std::sync::OnceLock::new();
#[cfg(windows)]
#[unsafe(no_mangle)]
extern "C" fn cybernet_input(data: *const u8, len: usize) {
    if data.is_null() || len > 16 * 1024 * 1024 {
        return;
    }
    // SAFETY: Qt keeps this immutable QByteArray alive during this synchronous call.
    let bytes = unsafe { std::slice::from_raw_parts(data, len) };
    if let Some(tx) = INPUT.get()
        && let Ok(v) = serde_json::from_slice(bytes)
    {
        let _ = tx.send(Event::Cmd(v));
    }
}
use cybernet::{
    LIMIT, Result,
    model::{Data, Settings},
    network::{self, Session},
    profile::{Batch, parse},
    storage::Vault,
};
use serde::Serialize;
use serde_json::{Value, json};
use std::sync::{
    Arc,
    atomic::{AtomicBool, AtomicUsize, Ordering},
};
use std::{
    io::{self, Read},
    path::PathBuf,
    sync::mpsc::{self, Receiver, Sender},
    thread,
    time::{Duration, Instant},
};

mod automation;
unsafe extern "C" {
    fn desktop(fd: i32) -> i32;
    #[cfg(windows)]
    fn cybernet_push(data: *const u8, len: usize);
}
#[derive(Serialize, Clone, Copy, PartialEq)]
enum State {
    Disconnected,
    Connecting,
    Connected,
    Reconnecting,
    Disconnecting,
    Error,
}
enum Event {
    Qr(u64, Result<String>),
    Filters(Result<()>),
    Cmd(Value),
    Pong(u64, i64),
    Finished,
    Feed(String, String, bool, Result<Batch>),
    Ip(u64, network::IpResult, bool),
    Quit,
}
#[derive(Default)]
struct Downloads {
    pending: std::collections::BTreeMap<String, (String, String)>,
    queue: std::collections::VecDeque<(String, bool)>,
    running: usize,
}
#[derive(Clone, Copy)]
struct Deadline {
    at: std::time::SystemTime,
    resume: Option<u64>,
}
struct App {
    preview: Option<Box<Data>>,
    watch: automation::Watch,
    deadline: Option<Deadline>,
    data: Data,
    vault: Vault,
    #[cfg(unix)]
    socket: UnixStream,
    tx: Sender<Event>,
    state: State,
    session: Option<Session>,
    visible: bool,
    testing: bool,
    cancel: Arc<AtomicBool>,
    progress: (usize, usize),
    feeds: Downloads,
    epoch: u64,
    retry: Option<Instant>,
    attempt: u32,
    last_refresh: Instant,
    dns_local: Option<network::LocalDns>,
    filter_running: bool,
    filter_check: Option<Instant>,
    schedules: std::collections::BTreeMap<String, Instant>,
}
fn string<'a>(v: &'a Value, k: &str) -> &'a str {
    v[k].as_str().unwrap_or("")
}
impl App {
    fn send(&mut self, v: Value) {
        #[cfg(unix)]
        let _ = writeln!(self.socket, "{v}");
        #[cfg(windows)]
        {
            let bytes = v.to_string();
            // SAFETY: the C++ receiver copies the byte slice before this call returns.
            unsafe {
                cybernet_push(bytes.as_ptr(), bytes.len());
            }
        }
    }
    fn info(&mut self, s: &str) {
        self.send(json!({"event":"info","text":s}))
    }
    fn update(&mut self) {
        // Group by destination for the lifetime of this snapshot only.
        let mut endpoints = std::collections::HashMap::new();
        let entries:Vec<_>=self.data.entries.iter().map(|e|{
            let endpoint=*endpoints.entry(cybernet::chain::endpoint(&e.profile)).or_insert(e.id);
            let card=self.data.cards.get(&e.group);
            json!({"endpoint":endpoint,"id":e.id,"name":e.profile.name,"country":e.profile.country,"kind":e.profile.kind,
                "transport":e.profile.transport,"security":if !e.profile.public_key.is_empty(){"REALITY"}else if e.profile.tls{"TLS"}else{""},
                "group":card.map_or("",|_|e.group.as_str()),"manual":if card.is_none(){e.group.as_str()}else{""},
                "excluded":e.excluded,"favorite":e.favorite,"ping":e.ping,"notice":e.profile.notice()})
        }).collect();
        let hosts: std::collections::BTreeMap<_, _> = self
            .data
            .feeds
            .iter()
            .filter_map(|(id, url)| Some((id, url::Url::parse(url).ok()?.host_str()?.to_owned())))
            .collect();
        let mut ids: Vec<_> = self.data.cards.keys().collect();
        ids.sort_by_key(|id| self.data.cards[*id].order);
        self.send(json!({"filters":cybernet::filters::status(&self.data.prefs.lists),"presets":self.data.presets.keys().collect::<Vec<_>>(),"hosts":hosts,"event":"data","entries":entries,"prefs":self.data.prefs,
            "selected":self.data.selected,"deviceFeeds":self.data.device_feeds,"feeds":ids,"cards":self.data.cards,
            "manualFull":self.data.manual_full,"manualCollapsed":self.data.manual_collapsed,"vault":self.vault.status(),"state":self.state,"testing":self.testing,"done":self.progress.0,"total":self.progress.1,
            "pending":self.feeds.pending.keys().collect::<Vec<_>>(),"refreshing":!self.feeds.pending.is_empty()}))
    }
    fn status(&mut self, state: State) {
        self.state = state;
        self.send(json!({"event":"state","state":state}))
    }
    fn schedule(&mut self, deadline: Option<Deadline>) {
        self.deadline = deadline;
        let when = deadline
            .and_then(|d| d.at.duration_since(std::time::UNIX_EPOCH).ok())
            .map(|d| d.as_secs());
        self.send(json!({"event":"schedule_vpn","when":when,"resume":deadline.is_some_and(|d|d.resume.is_some())}));
    }
    fn tick_timer(&mut self) {
        if let Some(d) = self.deadline
            && d.at <= std::time::SystemTime::now()
        {
            self.schedule(None);
            if let Some(id) = d.resume {
                if self.session.is_none()
                    && self.retry.is_none()
                    && self.data.selected == id
                    && self.dns_local.is_none()
                {
                    if let Err(e) = self.connect(false) {
                        self.info(e)
                    }
                } else {
                    self.info("resume_cancel")
                }
            } else if self.session.is_some() || self.retry.is_some() {
                self.disconnect();
                self.info("timer_stop")
            }
        }
    }
    fn disconnect(&mut self) {
        self.watch.owned = false;
        self.retry = None;
        self.epoch += 1;
        if self.session.is_some() {
            if self.data.prefs.stats
                && self.data.prefs.history_enabled
                && let Some(s) = self.session.as_mut()
                && let Ok(value) = s.sample()
            {
                self.send(json!({"event":"stats","value":value}))
            }
            self.status(State::Disconnecting);
            self.session = None
        }
        self.status(State::Disconnected);
    }
    fn connect(&mut self, retry: bool) -> Result<()> {
        if self.data.prefs.guard {
            return Err("guard_legacy");
        }
        if self.dns_local.is_some() {
            return Err("dns_stop");
        }
        self.data.current()?;
        if !retry {
            self.watch.owned = false;
            self.attempt = 0
        }
        self.status(if retry {
            State::Reconnecting
        } else {
            State::Connecting
        });
        match Session::from_data(&self.data) {
            Ok(session) => {
                if self.data.prefs.standby && !session.pool {
                    self.info("no_standby")
                }
                self.session = Some(session);
                self.epoch += 1;
                self.status(State::Connected);
                Ok(())
            }
            Err(err) => {
                if retry {
                    self.lost()
                } else {
                    self.status(State::Error)
                }
                Err(err)
            }
        }
    }
    fn lost(&mut self) {
        self.epoch += 1;
        self.session = None;
        if self.data.prefs.reconnect && self.attempt < 5 {
            self.retry = Some(Instant::now() + Duration::from_secs(1 << self.attempt));
            self.attempt += 1;
            self.status(State::Reconnecting)
        } else {
            self.status(State::Error);
            self.info("stopped")
        }
    }
    fn commit(&mut self, mut d: Data) -> Result<()> {
        d.normalize();
        self.vault.save(&d)?;
        if self.data.prefs.watch_enabled != d.prefs.watch_enabled
            || self.data.prefs.watch_apps != d.prefs.watch_apps
            || self.data.prefs.watch_stop != d.prefs.watch_stop
        {
            self.watch = Default::default();
        }
        self.data = d;
        if self.vault.daily(&self.data).is_err() {
            self.info("snapshot_fail")
        }
        self.update();
        Ok(())
    }
    fn begin(&mut self) {
        let p = &self.data.prefs;
        let (auto, refresh) = (p.auto, p.startup_refresh);
        if auto
            && self
                .data
                .current()
                .is_ok_and(|e| e.profile.notice().is_none())
            && let Err(e) = self.connect(false)
        {
            self.info(e)
        }
        if refresh {
            self.refresh("")
        }
    }
    fn report(
        &mut self,
        group: &str,
        added: usize,
        total: usize,
        duplicates: usize,
        errors: usize,
    ) {
        let label = self
            .data
            .cards
            .get(group)
            .map_or(group, |c| c.name.as_str());
        self.send(json!({"event":"imported","group":label,"added":added,"updated":total-added,"duplicates":duplicates,"errors":errors}))
    }
    fn enqueue(&mut self, id: String, url: String, name: String, device: bool) {
        if self.feeds.pending.contains_key(&id) {
            return;
        }
        self.feeds.pending.insert(id.clone(), (url, name));
        self.feeds.queue.push_back((id, device));
    }
    fn pump(&mut self) {
        while self.feeds.running < 4 {
            let Some((group, device)) = self.feeds.queue.pop_front() else {
                break;
            };
            let url = self.feeds.pending[&group].0.clone();
            let id = device.then(|| self.vault.device_id(&url)).transpose();
            let tx = self.tx.clone();
            let ua = self
                .data
                .cards
                .get(&group)
                .map(|c| &c.agent)
                .filter(|s| !s.is_empty())
                .unwrap_or(&self.data.prefs.agent)
                .clone();
            self.schedules.insert(group.clone(), Instant::now());
            self.feeds.running += 1;
            thread::spawn(move || {
                let result = id.and_then(|id| network::download(&url, &ua, id.as_deref()));
                let _ = tx.send(Event::Feed(group, url, device, result));
            });
        }
    }
    fn refresh(&mut self, group: &str) {
        if group.is_empty() {
            self.last_refresh = Instant::now();
        }
        let ids = if group.is_empty() {
            self.data.feeds.keys().cloned().collect::<Vec<_>>()
        } else {
            vec![group.to_string()]
        };
        for id in ids {
            if let Some(url) = self.data.feeds.get(&id) {
                self.enqueue(
                    id.clone(),
                    url.clone(),
                    String::new(),
                    self.data.device_feeds.contains(&id),
                )
            }
        }
        self.pump();
        self.update()
    }
    fn test(&mut self, id: u64) -> Result<()> {
        if self.testing {
            return Err("busy");
        }
        let jobs: Vec<_> = self
            .data
            .entries
            .iter()
            .filter(|e| !self.data.prefs.hops.contains(&e.id))
            .filter(|e| e.profile.notice().is_none() && (e.id == id || id == 0))
            .map(|e| (e.id, e.profile.clone()))
            .collect();
        if jobs.is_empty() {
            return Err("tcp");
        }
        for entry in &mut self.data.entries {
            if !self.data.prefs.hops.contains(&entry.id)
                && (id == 0 || entry.id == id)
                && entry.profile.notice().is_none()
            {
                entry.ping = Some(-4);
            }
        }
        self.cancel = Arc::default();
        let cancel = self.cancel.clone();
        self.progress = (0, jobs.len());
        self.testing = true;
        self.update();
        let settings = self.data.prefs.clone();
        let hops: Vec<_> = self
            .data
            .entries
            .iter()
            .filter(|e| settings.hops.contains(&e.id))
            .cloned()
            .collect();
        let threads = settings.threads.min(jobs.len()).min(8);
        let tx = self.tx.clone();
        let worker = thread::Builder::new().spawn(move || {
            let next = AtomicUsize::new(0);
            let work = || {
                while !cancel.load(Ordering::Relaxed) {
                    let Some((id, profile)) = jobs.get(next.fetch_add(1, Ordering::Relaxed)) else {
                        break;
                    };
                    let value =
                        network::probe_chain(profile, &settings, &cancel, jobs.len() > 1, &hops);
                    if cancel.load(Ordering::Relaxed) || tx.send(Event::Pong(*id, value)).is_err() {
                        break;
                    }
                }
            };
            // The coordinator also drains the queue if extra workers cannot start.
            let _ = std::panic::catch_unwind(|| {
                thread::scope(|scope| {
                    for _ in 1..threads {
                        let _ = thread::Builder::new().spawn_scoped(scope, work);
                    }
                    work();
                })
            });
            let _ = tx.send(Event::Finished);
        });
        if worker.is_err() {
            self.finish_probes();
            return Err("core");
        }
        Ok(())
    }
    fn finish_probes(&mut self) {
        self.testing = false;
        for entry in &mut self.data.entries {
            if entry.ping == Some(-4) {
                entry.ping = None
            }
        }
        self.update();
    }
    fn update_lists(&mut self, force: bool) -> Result<()> {
        if self.filter_running {
            return Ok(());
        }
        let lists = &self.data.prefs.lists;
        self.filter_check = Some(Instant::now());
        if !self.data.prefs.filtering || !lists.iter().any(|l| l.enabled) {
            return if force { Err("filter_none") } else { Ok(()) };
        }
        if !force && !cybernet::filters::needed(lists) {
            return Ok(());
        }
        let tx = self.tx.clone();
        let lists = lists.clone();
        thread::Builder::new()
            .spawn(move || {
                let _ = tx.send(Event::Filters(cybernet::filters::refresh(&lists, force)));
            })
            .map_err(|_| "core")?;
        self.filter_running = true;
        self.info("filter_start");
        Ok(())
    }
    fn cmd(&mut self, mut v: Value) -> Result<()> {
        if v["action"] == "qr" {
            let width = v["width"].as_u64().unwrap_or_default() as usize;
            let height = v["height"].as_u64().unwrap_or_default() as usize;
            let id = v["request"].as_u64().unwrap_or_default();
            let tx = self.tx.clone();
            if thread::Builder::new()
                .spawn(move || {
                    let decoded = std::panic::catch_unwind(|| {
                        cybernet::qr::decode(width, height, string(&v, "pixels"))
                    })
                    .unwrap_or(Err("qr"));
                    let _ = tx.send(Event::Qr(id, decoded));
                })
                .is_err()
            {
                self.send(json!({"event":"qr","request":id}))
            }
            return Ok(());
        }
        if v["action"] == "portable" {
            self.preview = None;
            if self.vault.status() != "saved" {
                return Err("storage");
            }
            if self.session.is_some()
                || self.retry.is_some()
                || self.deadline.is_some()
                || self.dns_local.is_some()
                || self.testing
                || self.filter_running
                || !self.feeds.pending.is_empty()
            {
                return Err("transfer_busy");
            }
            let Value::String(secret) = v["pass"].take() else {
                return Err("pass_length");
            };
            let password = zeroize::Zeroizing::new(secret);
            let path = std::path::Path::new(string(&v, "path"));
            if v["export"] == true {
                cybernet::storage::portable_save(path, &password, &self.data)?;
                self.info("done")
            } else {
                let d = cybernet::storage::portable_load(path, &password)?;
                let summary = json!({"event":"preview","servers":d.entries.len(),"subscriptions":d.feeds.len(),"profiles":d.presets.len(),"auto":d.prefs.watch_enabled||d.prefs.auto,"direct":d.prefs.direct_default});
                self.preview = Some(Box::new(d));
                self.send(summary);
            }
            return Ok(());
        }
        if v["action"] == "portable_decide" {
            let d = self.preview.take().ok_or("portable")?;
            if v["apply"] != true {
                return Ok(());
            }
            if self.session.is_some()
                || self.retry.is_some()
                || self.deadline.is_some()
                || self.dns_local.is_some()
                || self.testing
                || self.filter_running
                || !self.feeds.pending.is_empty()
            {
                return Err("transfer_busy");
            }
            let section = string(&v, "section");
            if section == "all" {
                self.commit(*d)?;
            } else {
                let mut next = self.data.clone();
                next.prefs = next.prefs.section(&d.prefs, section)?;
                self.commit(next)?;
            }
            self.schedules.clear();
            self.filter_check = None;
            self.info("done");
            return Ok(());
        }
        let act = string(&v, "action");
        let id = v["id"].as_u64().unwrap_or(0);
        let g = string(&v, "group");
        let text = string(&v, "text");
        match act {
            "filter_update" => return self.update_lists(true),
            "visible" => {
                self.visible = v["visible"] == true;
                return Ok(());
            }
            "migrate" => {
                self.vault.migrate(text, &mut self.data)?;
                self.update();
                self.begin();
                return Ok(());
            }
            "retry_storage" if self.vault.status() == "locked" => {
                let result = self.vault.load(&mut self.data);
                self.update();
                result?;
                self.begin();
                return Ok(());
            }
            _ if self.vault.status() != "saved" => return Err("storage"),
            "local_dns" => {
                if self.dns_local.take().is_none() {
                    if self.session.is_some() || self.retry.is_some() {
                        return Err("active");
                    }
                    self.dns_local = Some(network::LocalDns::start(&self.data.prefs)?);
                }
                self.send(json!({"event":"local_dns","on":self.dns_local.is_some()}));
                return Ok(());
            }
            "settings" | "restore" | "preset_use" if self.dns_local.is_some() => {
                return Err("dns_stop");
            }
            "fold" | "full" => {
                let full = act == "full";
                let value = v["value"] == true;
                let old = std::mem::replace(self.data.display_flag(g, full)?, value);
                if self.vault.save(&self.data).is_err() {
                    *self.data.display_flag(g, full)? = old;
                    return Err("storage");
                }
                self.send(json!({"event":act,"group":g,"value":value}));
                return Ok(());
            }
            "timer_cancel" => {
                self.schedule(None);
                return Ok(());
            }
            "vpn_timer" | "vpn_pause" => {
                let seconds = v["seconds"]
                    .as_u64()
                    .filter(|t| (60..=86400).contains(t))
                    .ok_or("settings")?;
                if self.data.prefs.guard || self.dns_local.is_some() || self.retry.is_some() {
                    return Err("timer_conflict");
                }
                let pause = act == "vpn_pause";
                if pause && self.session.is_none() {
                    return Err("select");
                }
                if self.session.is_none() {
                    self.connect(false)?
                }
                if pause {
                    self.disconnect()
                }
                self.watch.owned = false;
                self.schedule(Some(Deadline {
                    at: std::time::SystemTime::now() + Duration::from_secs(seconds),
                    resume: pause.then_some(self.data.selected),
                }));
                return Ok(());
            }
            "toggle" => {
                if self.deadline.is_some() {
                    self.schedule(None)
                }
                if self.session.is_some() || self.retry.is_some() {
                    self.disconnect();
                } else {
                    self.connect(false)?
                }
                return Ok(());
            }
            "cancel_test" => {
                self.cancel.store(true, Ordering::Relaxed);
                return Ok(());
            }
            "test" => return self.test(id),
            "device_feed" => {
                if self.feeds.pending.contains_key(g) {
                    return Err("busy");
                }
                if !self.data.feeds.contains_key(g) {
                    return Err("group");
                }
                let mut d = self.data.clone();
                if v["enabled"] == true {
                    d.device_feeds.insert(g.into());
                } else {
                    d.device_feeds.remove(g);
                }
                self.commit(d)?;
                if v["enabled"] == true {
                    self.refresh(g)
                }
                return Ok(());
            }
            "refresh" => {
                self.refresh(g);
                return Ok(());
            }
            "close_connection" => {
                self.session
                    .as_ref()
                    .ok_or("select")?
                    .close_connection(text)?;
                return Ok(());
            }
            "pause_filter" => {
                let seconds = v["seconds"].as_u64().ok_or("settings")?;
                let session = self.session.as_mut().ok_or("filter_unavailable")?;
                session.pause_filter(seconds)?;
                let until = session
                    .paused_until
                    .and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok())
                    .map_or(0, |t| t.as_secs());
                self.send(json!({"event":"filter_pause","until":until}));
                return Ok(());
            }
            "snapshots" => {
                let days = self.vault.snapshots()?;
                self.send(json!({"event":"snapshots","days":days}));
                return Ok(());
            }
            "blocks" => {
                let journal = self
                    .session
                    .as_ref()
                    .map(|s| &s.journal)
                    .or_else(|| self.dns_local.as_ref().map(|d| &d.1));
                self.send(journal.map_or_else(
                    || json!({"event":"blocks","enabled":false}),
                    |j| j.report(v["clear"] == true),
                ));
                return Ok(());
            }
            "monitor" => {
                let report = self
                    .session
                    .as_ref()
                    .ok_or("select")?
                    .monitor()
                    .unwrap_or_else(|_| json!({"event":"monitor","failed":true}));
                self.send(report);
                return Ok(());
            }
            "ip" => {
                if self.session.is_none() {
                    return Err("select");
                }
                let tx = self.tx.clone();
                let probe = self.session.as_ref().ok_or("select")?.dns_probe();
                let port = self.data.prefs.port;
                let epoch = self.epoch;
                thread::Builder::new()
                    .spawn(move || {
                        let dns_ok = probe();
                        let _ = tx.send(Event::Ip(epoch, network::ip_report(port), dns_ok));
                    })
                    .map_err(|_| "ip_curl")?;
                self.send(json!({"event":"ip_pending"}));
                return Ok(());
            }
            "export" => {
                let e = self
                    .data
                    .entries
                    .iter()
                    .find(|e| e.id == id)
                    .ok_or("select")?;
                self.send(json!({"event":"export","id":id,"text":serde_json::to_string_pretty(&e.profile).map_err(|_|"format")?}));
                return Ok(());
            }
            "subscribe" | "change_url" => {
                let url = cybernet::model::canonical_url(text.trim())?;
                if self.feeds.pending.values().any(|(u, _)| u == &url) {
                    return Err("busy");
                }
                let existing = self.data.find_url(&url);
                if act == "change_url" {
                    if !self.data.feeds.contains_key(g) {
                        return Err("group");
                    }
                    if self.feeds.pending.contains_key(g) {
                        return Err("busy");
                    }
                    if existing.is_some_and(|id| id != g) {
                        return Err("duplicate_url");
                    }
                    // Consent belongs to the old URL. Never forward a device ID on a URL change.
                    self.enqueue(g.into(), url, String::new(), false);
                } else if let Some(id) = existing {
                    let id = id.to_string();
                    if self.feeds.pending.contains_key(&id) {
                        return Err("busy");
                    }
                    self.refresh(&id);
                    return Ok(());
                } else {
                    if !g.is_empty() && !cybernet::model::valid_title(g) {
                        return Err("group");
                    }
                    self.enqueue(self.data.new_id()?, url, g.into(), v["device"] == true);
                }
                self.pump();
                self.update();
                return Ok(());
            }
            _ => {}
        }
        let active = self.session.is_some() || self.retry.is_some();
        let mut d = self.data.clone();
        let mut switch = false;
        match act {
            "checkpoint" => {
                self.vault.checkpoint(&self.data)?;
                self.info("done");
                return Ok(());
            }
            "reset_section" => {
                if active || self.dns_local.is_some() || self.deadline.is_some() {
                    return Err("transfer_busy");
                }
                d.prefs = d.prefs.section(&Settings::default(), text)?;
                self.filter_check = None;
            }
            "restore_day" => {
                if active
                    || self.testing
                    || !self.feeds.pending.is_empty()
                    || self.filter_running
                    || self.dns_local.is_some()
                    || self.deadline.is_some()
                {
                    return Err("transfer_busy");
                }
                d = self.vault.restore_day(id)?;
                self.schedules.clear();
            }
            "restore" => {
                if active || self.testing || !self.feeds.pending.is_empty() {
                    return Err("busy");
                }
                d = self.vault.restore()?;
                self.schedules.clear();
            }
            "preset_save" => {
                let name = text.trim();
                if name.is_empty()
                    || name.len() > 96
                    || name.chars().any(char::is_control)
                    || d.presets.contains_key(name)
                {
                    return Err("duplicate");
                }
                d.presets
                    .insert(name.to_string(), (d.prefs.clone(), d.selected));
            }
            "preset_delete" => {
                d.presets.remove(text).ok_or("select")?;
            }
            "preset_use" => {
                if active || self.testing {
                    return Err("active");
                }
                let (prefs, server) = d.presets.get(text).ok_or("select")?.clone();
                prefs.validate()?;
                if server != 0 {
                    d.selected = server;
                    d.current()?;
                }
                d.prefs = prefs;
            }
            "quick_rule" => {
                cybernet::policy::quick(
                    &mut d.prefs,
                    string(&v, "kind"),
                    text,
                    string(&v, "target"),
                )?;
                self.commit(d)?;
                self.info("rule_saved");
                return Ok(());
            }
            "settings" => {
                let s: Settings =
                    serde_json::from_value(v["prefs"].clone()).map_err(|_| "settings")?;
                s.validate()?;
                if active {
                    return Err("active");
                }
                if let Some(exit) = v.get("chain_exit") {
                    if self.testing {
                        return Err("active");
                    }
                    if s.hops.is_empty() {
                        return Err("chain");
                    }
                    d.selected = exit.as_u64().filter(|id| *id != 0).ok_or("select")?;
                    d.current()?;
                }
                d.prefs = s
            }
            "select" | "quality" | "best" => {
                d.selected = if act == "quality" {
                    d.entries
                        .iter()
                        .filter(|e| !d.prefs.hops.contains(&e.id))
                        .filter(|e| {
                            !e.excluded
                                && e.profile.notice().is_none()
                                && e.ping.is_some_and(|p| p >= 0)
                        })
                        .filter_map(|e| e.quality.score().map(|score| (score, e.id)))
                        .min()
                        .ok_or("measure")?
                        .1
                } else if act == "best" {
                    d.entries
                        .iter()
                        .filter(|e| !d.prefs.hops.contains(&e.id))
                        .filter(|e| !e.excluded && e.profile.notice().is_none())
                        .filter_map(|e| e.ping.filter(|x| *x >= 0).map(|p| (p, e.id)))
                        .min()
                        .ok_or("measure")?
                        .1
                } else {
                    id
                };
                d.current()?;
                switch = active && d.selected != self.data.selected;
            }
            "exclude" => {
                let e = d.entries.iter_mut().find(|e| e.id == id).ok_or("select")?;
                e.excluded = !e.excluded;
            }
            "favorite" => {
                let e = d.entries.iter_mut().find(|e| e.id == id).ok_or("select")?;
                e.favorite = !e.favorite
            }
            "remove" | "remove_many" => {
                let ids = if act == "remove" {
                    vec![id]
                } else {
                    serde_json::from_value::<Vec<u64>>(v["ids"].clone()).map_err(|_| "format")?
                };
                d.remove_servers(&ids, active, v["manual"] == true)?;
            }
            "schedule" => {
                let card = d.cards.get_mut(g).ok_or("group")?;
                let hours = v["hours"].as_u64().ok_or("settings")?;
                if hours > 720 || text.len() > 128 || !text.bytes().all(|b| (32..127).contains(&b))
                {
                    return Err("settings");
                }
                if let Some(tags) = v["tags"].as_str() {
                    if tags.len() > 512 || tags.chars().any(char::is_control) {
                        return Err("settings");
                    }
                    card.tags = tags.trim().to_string();
                }
                card.hours = hours;
                card.agent = text.to_string()
            }
            "rename" => d.rename(g, text)?,
            "unsubscribe" => {
                if self.feeds.pending.contains_key(g) || active && d.current()?.group == g {
                    return Err("active");
                }
                d.remove_feed(g)?;
            }
            "import" => {
                let batch = network::checked_import(text)?;
                let errors = batch.errors;
                if batch.profiles.is_empty() && errors > 0 {
                    self.report(g, 0, 0, 0, errors);
                }
                let mut p = batch.require_profiles()?;
                if id != 0 {
                    if active && id == d.selected {
                        return Err("active");
                    }
                    let parent = &d.entries.iter().find(|x| x.id == id).ok_or("select")?.group;
                    if errors != 0
                        || p.len() != 1
                        || d.entries
                            .iter()
                            .any(|e| e.id != id && &e.group == parent && e.profile == p[0])
                    {
                        return Err("duplicate");
                    }
                    let e = d.entries.iter_mut().find(|e| e.id == id).ok_or("select")?;
                    e.profile = p.remove(0);
                    e.quality = Default::default();
                    e.ping = None;
                } else {
                    let input = p.len();
                    let n = match d.merge(p, g, None) {
                        Ok(n) => n,
                        Err("duplicate") => {
                            self.report(g, 0, 0, input, errors);
                            return Ok(());
                        }
                        Err(e) => return Err(e),
                    };
                    self.commit(d)?;
                    self.report(g, n, n, input - n, errors);
                    return Ok(());
                }
            }
            _ => return Err("format"),
        }
        let changed = d.prefs.hops != self.data.prefs.hops;
        if changed && self.testing {
            return Err("active");
        }
        if (changed
            || matches!(
                act,
                "select" | "best" | "quality" | "preset_use" | "settings"
            ))
            && (!d.prefs.hops.is_empty() || d.prefs.listeners.iter().any(|l| l.enabled))
        {
            let p = &d.current()?.profile;
            let mut c = network::config(p, &d.prefs, 1, "")?;
            cybernet::chain::attach(&mut c, &d.prefs, &d.entries, p)?;
            cybernet::listeners::attach(&mut c, &d.prefs, &d.entries)?;
        }
        if changed {
            for e in &mut d.entries {
                e.ping = None;
                e.quality = Default::default();
            }
        }
        self.commit(d)?;
        if self.deadline.is_some_and(|d| d.resume.is_some())
            && matches!(
                act,
                "select" | "quality" | "best" | "settings" | "restore" | "preset_use"
            )
        {
            self.schedule(None);
            self.info("resume_cancel")
        }
        if matches!(act, "settings" | "restore" | "restore_day" | "preset_use") {
            self.filter_check = None;
            self.send(json!({"event":"applied"}))
        }
        if switch {
            self.disconnect();
            self.connect(false)?
        }
        Ok(())
    }
    fn event(&mut self, e: Event) -> Result<()> {
        match e {
            Event::Qr(id, result) => {
                self.send(json!({"event":"qr","request":id,"text":result.ok()}))
            }
            Event::Filters(result) => {
                self.filter_running = false;
                self.send(json!({"event":"filters","filters":cybernet::filters::status(&self.data.prefs.lists)}));
                self.info(if result.is_ok() {
                    "filter_ok"
                } else {
                    "filter_fail"
                });
            }
            Event::Cmd(v) => self.cmd(v)?,
            Event::Pong(id, p) => {
                self.progress.0 += 1;
                let index = self
                    .data
                    .entries
                    .iter()
                    .position(|x| x.id == id && x.ping == Some(-4));
                if let Some(i) = index {
                    self.data.entries[i].quality.record(p);
                    self.data.entries[i].ping = Some(p);
                }
                self.send(
                    json!({"event":"pong","index":index,"id":id,"ping":p,"done":self.progress.0}),
                );
            }
            Event::Finished => {
                self.finish_probes();
                if self.cancel.load(Ordering::Relaxed) {
                    self.info("cancelled")
                } else if self.progress.0 != self.progress.1 {
                    self.info("core")
                } else {
                    self.info("done")
                }
            }
            Event::Feed(group, url, device, r) => {
                self.feeds.running -= 1;
                let supplied = self
                    .feeds
                    .pending
                    .remove(&group)
                    .map(|p| p.1)
                    .unwrap_or_default();
                self.pump();
                let now = std::time::SystemTime::now()
                    .duration_since(std::time::UNIX_EPOCH)
                    .unwrap_or_default()
                    .as_secs();
                if !r.as_ref().is_ok_and(|b| !b.profiles.is_empty())
                    && self.data.cards.contains_key(&group)
                {
                    let card = self.data.cards.get_mut(&group).ok_or("group")?;
                    card.record(cybernet::subscription::Refresh {
                        at: now,
                        count: None,
                        added: 0,
                        removed: 0,
                        skipped: 0,
                    });
                    self.vault.save(&self.data)?;
                }
                let batch = r.map_err(|e| {
                    if device && e == "device_required" {
                        "device_refused"
                    } else {
                        e
                    }
                })?;
                let errors = batch.errors;
                let usage = batch.usage;
                if batch.profiles.is_empty() {
                    self.report(&group, 0, 0, 0, errors);
                }
                let new = !self.data.feeds.contains_key(&group);
                let mut batch = batch;
                let title = if !supplied.is_empty() {
                    supplied
                } else {
                    batch.title.take().unwrap_or_else(|| {
                        url::Url::parse(&url)
                            .ok()
                            .and_then(|u| u.host_str().map(|h| h.chars().take(80).collect()))
                            .unwrap_or_default()
                    })
                };
                let profiles = batch.require_profiles().map_err(|e| {
                    if device && e == "device_required" {
                        "device_refused"
                    } else {
                        e
                    }
                })?;
                let mut d = self.data.clone();
                let replace = d
                    .current()
                    .is_ok_and(|e| e.group == group && e.profile.notice().is_some());
                let input = profiles.len();
                let next = d.next;
                if let Some(old) = d.feeds.get_mut(&group)
                    && old != &url
                {
                    *old = url.clone();
                    d.device_feeds.remove(&group);
                }
                let old_count = d.entries.iter().filter(|e| e.group == group).count();
                let name = new.then(|| d.unique_title(&title));
                let n = d.merge(profiles, &group, Some(&url))?;
                let card = d.cards.get_mut(&group).ok_or("group")?;
                if let Some(name) = name {
                    card.name = name
                }
                card.updated = now;
                card.usage = usage;
                let added = (d.next - next) as usize;
                card.record(cybernet::subscription::Refresh {
                    at: now,
                    count: Some(n),
                    added,
                    removed: (old_count + added).saturating_sub(n),
                    skipped: errors + input.saturating_sub(n),
                });
                if device {
                    d.device_feeds.insert(group.clone());
                }
                if replace && let Some(e) = d.entries.iter().find(|e| e.group == group) {
                    d.selected = e.id
                }
                if (self.session.is_some() || self.retry.is_some())
                    && d.selected != self.data.selected
                {
                    return Err("active");
                }
                self.commit(d)?;
                self.report(&group, added, n, input - n, errors)
            }
            Event::Ip(epoch, r, dns_ok) => {
                if self.epoch == epoch {
                    self.send(
                        json!({"event":"ip","dns_ok":dns_ok,"address":r.as_ref().ok().map(ToString::to_string),"failures":r.err()}),
                    );
                }
            }
            Event::Quit => {}
        }
        Ok(())
    }
    fn run(mut self, rx: Receiver<Event>) {
        self.data.prefs.tun = self.vault.initial_tun();
        let result = self.vault.load(&mut self.data);
        self.update();
        if result.is_ok() {
            self.begin()
        }
        loop {
            let delay = if let Some(t) = self.retry {
                t.saturating_duration_since(Instant::now())
            } else if self.session.is_some() {
                Duration::from_secs(if self.visible && self.data.prefs.stats {
                    self.data.prefs.interval
                } else {
                    5
                })
            } else if !self.data.feeds.is_empty()
                && (self.data.prefs.refresh > 0 || self.data.cards.values().any(|c| c.hours > 0))
            {
                Duration::from_secs(60)
            } else {
                Duration::from_secs(86400)
            };
            let delay =
                if self.data.prefs.filtering && self.data.prefs.lists.iter().any(|l| l.enabled) {
                    if self
                        .filter_check
                        .is_none_or(|t| t.elapsed().as_secs() >= 300)
                    {
                        let _ = self.update_lists(false);
                    }
                    delay.min(Duration::from_secs(300))
                } else {
                    delay
                };
            let delay = if self.dns_local.is_some() {
                delay.min(Duration::from_secs(5))
            } else {
                delay
            };
            if self.dns_local.as_mut().is_some_and(|dns| !dns.alive()) {
                self.dns_local = None;
                self.send(json!({"event":"local_dns","on":false}));
                self.info("dns_local")
            }
            let delay = self.deadline.map_or(delay, |d| {
                delay
                    .min(
                        d.at.duration_since(std::time::SystemTime::now())
                            .unwrap_or_default(),
                    )
                    .min(Duration::from_secs(30))
            });
            let delay = self
                .session
                .as_ref()
                .and_then(|s| s.paused_until)
                .map_or(delay, |t| {
                    delay.min(
                        t.duration_since(std::time::SystemTime::now())
                            .unwrap_or_default(),
                    )
                });
            let delay = self.watch_delay(delay);
            match rx.recv_timeout(delay) {
                Ok(Event::Quit) | Err(mpsc::RecvTimeoutError::Disconnected) => break,
                Ok(e) => {
                    let feed = matches!(e, Event::Feed(..));
                    if let Err(msg) = self.event(e) {
                        if feed {
                            self.update()
                        }
                        self.info(msg)
                    }
                }
                Err(_) => {}
            }
            self.tick_timer();
            if let Some(session) = self.session.as_mut()
                && session
                    .paused_until
                    .is_some_and(|t| t <= std::time::SystemTime::now())
            {
                if session.pause_filter(0).is_ok() {
                    self.send(json!({"event":"filter_pause","until":0}));
                } else {
                    session.paused_until =
                        Some(std::time::SystemTime::now() + Duration::from_secs(30));
                    self.info("filter_retry");
                }
            }
            if self.retry.is_some_and(|t| t <= Instant::now()) {
                self.retry = None;
                if let Err(e) = self.connect(true) {
                    self.info(e)
                }
            }
            if let Some(session) = &mut self.session {
                if !session.alive() {
                    self.lost()
                } else {
                    if session.started.elapsed().as_secs() > 60 {
                        self.attempt = 0
                    }
                    if self.data.prefs.stats
                        && (self.visible || self.data.prefs.history_enabled)
                        && session.last.2.elapsed().as_secs()
                            >= if self.visible {
                                self.data.prefs.interval
                            } else {
                                60
                            }
                    {
                        let sample = session.sample().unwrap_or(Value::Null);
                        self.send(json!({"event":"stats","value":sample}))
                    }
                }
            }
            if self.last_refresh.elapsed().as_secs() >= 60 {
                self.last_refresh = Instant::now();
                let now = std::time::SystemTime::now()
                    .duration_since(std::time::UNIX_EPOCH)
                    .unwrap_or_default()
                    .as_secs();
                let due: Vec<_> =
                    self.data
                        .cards
                        .iter()
                        .filter(|(id, c)| {
                            let hours = if c.hours == 0 {
                                self.data.prefs.refresh
                            } else {
                                c.hours
                            };
                            hours > 0
                                && c.next_refresh(self.data.prefs.refresh)
                                    .is_some_and(|t| t <= now)
                                && self.schedules.get(*id).is_none_or(|t| {
                                    t.elapsed().as_secs() >= hours.saturating_mul(3600)
                                })
                        })
                        .map(|(id, _)| id.clone())
                        .collect();
                for id in due {
                    self.refresh(&id)
                }
            }
        }
    }
}

fn main() {
    if let Some(cmd) = std::env::args().nth(1)
        && matches!(
            cmd.as_str(),
            "--version" | "--check-settings" | "--check-profiles"
        )
    {
        let res = (|| -> Result<Value> {
            if cmd == "--version" {
                return Ok(json!({"version":env!("CARGO_PKG_VERSION")}));
            }
            let mut input = String::new();
            io::stdin()
                .take(LIMIT as u64 + 1)
                .read_to_string(&mut input)
                .map_err(|_| "format")?;
            if input.len() > LIMIT {
                return Err("size");
            }
            if cmd == "--check-settings" {
                let s: Settings = serde_json::from_str(&input).map_err(|_| "settings")?;
                s.validate()?;
                Ok(json!({"valid":true,"rules":s.routes.len()}))
            } else {
                let b = network::checked_import(&input)?;
                Ok(json!({"accepted":b.profiles.len(),"errors":b.errors}))
            }
        })();
        match res {
            Ok(v) => println!("{v}"),
            Err(e) => {
                println!("{}", json!({"error":e}));
                std::process::exit(2)
            }
        }
        return;
    }

    if std::env::args().nth(1).as_deref() == Some("--proxy-lease") {
        let Some(port) = std::env::args().nth(2).and_then(|s| s.parse().ok()) else {
            return;
        };
        if cybernet::platform::serve(port).is_err() {
            std::process::exit(1)
        }
        return;
    }

    if std::env::args().nth(1).as_deref() == Some("--check") {
        let mut s = String::new();
        let ok = io::stdin()
            .take(LIMIT as u64 + 1)
            .read_to_string(&mut s)
            .is_ok()
            && parse(&s)
                .and_then(|p| network::validate_profiles(&p))
                .is_ok();
        if !ok {
            eprintln!("Invalid profile or unavailable sing-box");
            std::process::exit(1)
        }
        return;
    }
    #[cfg(windows)]
    let dir =
        PathBuf::from(std::env::var_os("LOCALAPPDATA").expect("LOCALAPPDATA")).join("CyberNet");
    #[cfg(unix)]
    let dir = std::env::var_os("XDG_CONFIG_HOME")
        .map(PathBuf::from)
        .unwrap_or_else(|| PathBuf::from(std::env::var_os("HOME").expect("HOME")).join(".config"))
        .join("cybernet");
    #[cfg(windows)]
    if cybernet::migration::migrate(&dir.with_file_name("HackNet"), &dir).is_err() {
        eprintln!("Close the previous client and check storage permissions");
        std::process::exit(1)
    }
    let Ok(vault) = Vault::open(dir) else {
        eprintln!("CyberNet is already running or cannot access storage");
        std::process::exit(1)
    };
    #[cfg(unix)]
    let (socket, ui) = UnixStream::pair().expect("socketpair");
    #[cfg(unix)]
    let reader = socket.try_clone().expect("socket");
    let (tx, rx) = mpsc::channel();
    let send = tx.clone();
    #[cfg(windows)]
    cybernet::init_app_group();
    #[cfg(windows)]
    let _ = INPUT.set(send.clone());
    #[cfg(unix)]
    thread::spawn(move || {
        for line in BufReader::new(reader).lines().map_while(|r| r.ok()) {
            if let Ok(cmd) = serde_json::from_str(&line)
                && send.send(Event::Cmd(cmd)).is_err()
            {
                return;
            }
        }
        let _ = send.send(Event::Quit);
    });
    let worker = thread::spawn(move || {
        App {
            data: Data::default(),
            vault,
            #[cfg(unix)]
            socket,
            tx,
            state: State::Disconnected,
            session: None,
            visible: true,
            testing: false,
            cancel: Default::default(),
            progress: (0, 0),
            feeds: Downloads::default(),
            epoch: 0,
            retry: None,
            attempt: 0,
            last_refresh: Instant::now(),
            dns_local: None,
            filter_running: false,
            filter_check: None,
            preview: None,
            watch: Default::default(),
            deadline: None,
            schedules: Default::default(),
        }
        .run(rx)
    });
    // SAFETY: transfer ownership of one connected socket to the GUI on the main thread.
    #[cfg(unix)]
    let code = unsafe { desktop(ui.into_raw_fd()) };
    #[cfg(windows)]
    // SAFETY: Qt runs on the main thread. Windows uses a message queue, no descriptor.
    let code = unsafe { desktop(-1) };
    #[cfg(windows)]
    let _ = send.send(Event::Quit);
    let _ = worker.join();
    std::process::exit(code)
}

#[cfg(test)]
mod tests {
    use super::*;
    fn with_app(name: &str, run: impl FnOnce(&mut App)) {
        let dir = std::env::temp_dir().join(format!("hn-{name}-{}", std::process::id()));
        #[cfg(unix)]
        let (socket, _ui) = UnixStream::pair().unwrap();
        let mut app = App {
            data: Data::default(),
            vault: Vault::open(dir.clone()).unwrap(),
            #[cfg(unix)]
            socket,
            tx: mpsc::channel().0,
            state: State::Connected,
            session: None,
            visible: true,
            testing: false,
            cancel: Default::default(),
            progress: (0, 0),
            feeds: Downloads::default(),
            epoch: 0,
            retry: None,
            attempt: 0,
            last_refresh: Instant::now(),
            dns_local: None,
            filter_running: false,
            filter_check: None,
            preview: None,
            watch: Default::default(),
            deadline: None,
            schedules: Default::default(),
        };

        app.vault.load(&mut app.data).unwrap();
        app.state = State::Disconnected;
        run(&mut app);
        drop(app);
        std::fs::remove_dir_all(dir).unwrap();
    }
    #[test]
    fn change_chain_and_exit_together() {
        with_app("chain-exit", |app| {
            app.data
                .merge(
                    parse("http://127.0.0.1:31101#First\nhttp://127.0.0.1:31102#Second").unwrap(),
                    "",
                    None,
                )
                .unwrap();
            let first = app.data.entries[0].id;
            let second = app.data.entries[1].id;
            let settings = Settings {
                hops: vec![first],
                tun: false,
                ..Default::default()
            };
            app.cmd(json!({"action":"settings","chain_exit":second,"prefs":settings}))
                .unwrap();
            assert_eq!(app.data.selected, second);
            assert_eq!(app.data.prefs.hops, [first]);
            assert_eq!(
                app.cmd(json!({"action":"settings","chain_exit":first,"prefs":settings})),
                Err("chain")
            );
            assert_eq!(
                app.cmd(json!({"action":"settings","chain_exit":12345,"prefs":settings})),
                Err("select")
            );
            assert_eq!(app.data.selected, second);
            assert_eq!(app.data.prefs.hops, [first]);
            app.cmd(json!({"action":"settings","chain_exit":first,"prefs":Settings{hops:vec![second],..settings}})).unwrap();
            assert_eq!(app.data.selected, first);
            assert_eq!(app.data.prefs.hops, [second]);
        });
    }
    #[test]
    fn legacy_notice_replaced_and_failed_refresh_preserves_group() {
        with_app("legacy", |app| {
            let group = "netz.tg";
            let url = "https://example.invalid/sub";
            let mut old =
                parse("vless://53f39753-fab1-48b3-a182-a22a34e32b3c@127.0.0.1:32111#Legacy")
                    .unwrap();
            old[0].name = "❌ Приложение не поддерживается".into();
            app.data.merge(old, group, Some(url)).unwrap();
            assert_eq!(app.connect(false), Err("device_required"));
            assert!(app.session.is_none());
            let result = cybernet::profile::parse_batch(
                "vless://53f39753-fab1-48b3-a182-a22a34e32b3c@127.0.0.1:32112#New",
            );
            app.feeds.running = 1;
            app.event(Event::Feed(group.into(), url.into(), true, result))
                .unwrap();
            assert_eq!(app.data.current().unwrap().profile.name, "New");
            assert!(app.data.device_feeds.contains(group));
            app.feeds.running = 1;
            assert_eq!(
                app.event(Event::Feed(
                    group.into(),
                    url.into(),
                    true,
                    Err("device_required")
                )),
                Err("device_refused")
            );
            assert_eq!(app.data.current().unwrap().profile.name, "New");
            app.cmd(json!({"action":"device_feed","group":group,"enabled":false}))
                .unwrap();
            assert!(!app.data.device_feeds.contains(group));
            let history = &app.data.cards[group].history;
            assert_eq!(history[0].count, None);
            assert_eq!(history[1].count, Some(1));
        });
    }
    #[test]
    #[ignore = "local sing-box"]
    fn timer_cycle() {
        let dir = std::env::temp_dir().join(format!("hn-timer-{}", std::process::id()));
        #[cfg(unix)]
        let (socket, _ui) = UnixStream::pair().unwrap();
        let mut app = App {
            data: Data::default(),
            vault: Vault::open(dir.clone()).unwrap(),
            #[cfg(unix)]
            socket,
            tx: mpsc::channel().0,
            state: State::Disconnected,
            session: None,
            visible: true,
            testing: false,
            cancel: Default::default(),
            progress: (0, 0),
            feeds: Downloads::default(),
            epoch: 0,
            retry: None,
            attempt: 0,
            last_refresh: Instant::now(),
            dns_local: None,
            filter_running: false,
            filter_check: None,
            preview: None,
            watch: Default::default(),
            deadline: None,
            schedules: Default::default(),
        };

        app.vault.load(&mut app.data).unwrap();
        app.data
            .merge(
                cybernet::profile::parse("socks5://127.0.0.1:39133#Local").unwrap(),
                "",
                None,
            )
            .unwrap();
        app.data.prefs.tun = false;
        app.data.prefs.port = 39134;
        let stop = json!({"action":"vpn_timer","seconds":60});
        app.cmd(stop.clone()).unwrap();
        assert!(app.session.is_some());
        app.deadline.as_mut().unwrap().at = std::time::UNIX_EPOCH;
        app.tick_timer();
        assert!(app.session.is_none());
        app.connect(false).unwrap();
        app.cmd(json!({"action":"vpn_pause","seconds":60})).unwrap();
        assert!(app.session.is_none());
        app.deadline.as_mut().unwrap().at = std::time::UNIX_EPOCH;
        app.tick_timer();
        assert!(app.session.is_some());
        app.disconnect();
        app.data.prefs.watch_enabled = true;
        app.data.prefs.watch_stop = true;
        assert_eq!(app.data.prefs.validate(), Err("watch_config"));
        app.data.prefs.watch_apps = vec!["C:/Apps/Test.exe".into()];
        app.data.prefs.validate().unwrap();
        app.watch_event(1).unwrap();
        assert!(app.watch.owned && app.session.is_some());
        for v in [0, -1, 0, 1, 0] {
            app.watch_event(v).unwrap();
            assert!(app.session.is_some());
        }
        app.watch_event(0).unwrap();
        assert!(app.session.is_none());
        app.connect(false).unwrap();
        for v in [1, 0, 0] {
            app.watch_event(v).unwrap();
        }
        assert!(app.session.is_some());
        app.disconnect();
        app.watch_event(1).unwrap();
        assert!(app.session.is_some());
        app.cmd(json!({"action":"toggle"})).unwrap();
        app.watch_event(1).unwrap();
        assert!(app.session.is_none());
        for v in [0, 0, 1] {
            app.watch_event(v).unwrap();
        }
        assert!(app.session.is_some());
        app.cmd(stop.clone()).unwrap();
        for v in [0, 0] {
            app.watch_event(v).unwrap();
        }
        assert!(app.session.is_some());
        app.disconnect();
        app.schedule(None);
        app.data.prefs.guard = true;
        app.watch_event(1).unwrap();
        assert!(app.session.is_none());
        assert_eq!(app.cmd(stop), Err("timer_conflict"));
        drop(app);
        std::fs::remove_dir_all(dir).unwrap();
    }
    #[test]
    fn bounded_retries_and_cancel() {
        let dir = std::env::temp_dir().join(format!("hn-state-{}", std::process::id()));
        #[cfg(unix)]
        let (socket, _ui) = UnixStream::pair().unwrap();
        let mut app = App {
            data: Data::default(),
            vault: Vault::open(dir.clone()).unwrap(),
            #[cfg(unix)]
            socket,
            tx: mpsc::channel().0,
            state: State::Connected,
            session: None,
            visible: true,
            testing: false,
            cancel: Default::default(),
            progress: (0, 0),
            feeds: Downloads::default(),
            epoch: 0,
            retry: None,
            attempt: 0,
            last_refresh: Instant::now(),
            dns_local: None,
            filter_running: false,
            filter_check: None,
            preview: None,
            watch: Default::default(),
            deadline: None,
            schedules: Default::default(),
        };
        for n in 0..5 {
            app.retry = None;
            app.lost();
            assert!(app.state == State::Reconnecting);
            assert!(
                app.retry
                    .unwrap()
                    .saturating_duration_since(Instant::now())
                    .as_millis()
                    >= ((1_u128 << n) * 1000 - 100)
            )
        }
        app.retry = None;
        app.lost();
        assert!(app.state == State::Error && app.retry.is_none());
        app.disconnect();
        assert!(app.state == State::Disconnected && app.retry.is_none());
        drop(app);
        std::fs::remove_dir_all(dir).unwrap();
    }
}
