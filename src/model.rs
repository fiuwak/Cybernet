use crate::{Result, profile::Profile};
use serde::{Deserialize, Serialize};
use std::net::IpAddr;

#[derive(Clone, Serialize, Deserialize)]
#[serde(default, deny_unknown_fields)]
pub struct Settings {
    pub lists: Vec<crate::filters::List>,
    pub fakeip: bool,
    pub fake_range: String,
    pub fake_except: String,
    pub secure_boot: bool,
    pub ttl: u32,
    pub backup_days: u8,
    pub history_enabled: bool,
    pub blocked_ports: String,
    pub block_quic: bool,
    pub hops: Vec<u64>,
    pub listeners: Vec<crate::listeners::Listener>,
    pub standby: bool,
    pub standby_seconds: u64,
    pub split_sites: bool,
    pub sites_only: bool,
    pub sites: String,
    pub tun_recovery: bool,
    pub app_mode: u8,
    pub last_app_mode: u8,
    pub apps: Vec<String>,
    pub records: String,
    pub watch_interval: u8,
    pub watch_grace: u8,
    pub split_dns: String,
    pub allow: String,
    pub block: String,
    pub routes: Vec<crate::policy::Rule>,
    pub stack: String,
    pub strict: bool,
    pub mining: bool,
    pub telemetry: bool,
    pub analytics: bool,
    pub trackers: bool,
    pub ads: bool,
    pub filtering: bool,
    pub block_journal: bool,
    pub direct_default: bool,
    pub advanced: bool,
    pub guard: bool,
    pub en: bool,
    pub amoled: bool,
    pub compact: bool,
    // Older vaults and presets include this switch. Consume it without retaining it.
    #[serde(rename = "quotes", skip_serializing)]
    pub retired_quotes: serde::de::IgnoredAny,
    pub stats: bool,
    pub animations: bool,
    pub reconnect: bool,
    // Consume this retired field in old vaults and presets without retaining it.
    #[serde(rename = "discord", skip_serializing)]
    pub retired_activity: serde::de::IgnoredAny,
    pub watch_enabled: bool,
    pub watch_stop: bool,
    pub watch_apps: Vec<String>,
    pub auto: bool,
    pub tray: bool,
    pub minimized: bool,
    pub tun: bool,
    pub system_proxy: bool,
    pub port: u16,
    pub mtu: u16,
    pub lan: bool,
    pub udp: bool,
    pub rules: String,
    pub bypass_apps: String,
    pub dns: String,
    pub resolver: String,
    pub cache: bool,
    pub ipv6: bool,
    pub interval: u64,
    pub threads: usize,
    pub refresh: u64,
    pub startup_refresh: bool,
    pub agent: String,
}
impl Default for Settings {
    fn default() -> Self {
        Self {
            lists: vec![],
            fakeip: false,
            fake_range: "198.18.0.0/15".into(),
            fake_except: String::new(),
            secure_boot: false,
            ttl: 0,
            backup_days: 0,
            history_enabled: false,
            blocked_ports: String::new(),
            block_quic: false,
            hops: vec![],
            listeners: vec![],
            standby: false,
            standby_seconds: 60,
            split_sites: false,
            sites_only: false,
            sites: String::new(),
            tun_recovery: false,
            app_mode: 0,
            last_app_mode: 1,
            apps: Vec::new(),
            advanced: false,
            direct_default: false,
            filtering: false,
            block_journal: false,
            ads: false,
            trackers: false,
            analytics: false,
            telemetry: false,
            mining: false,
            strict: true,
            stack: "system".into(),
            routes: Vec::new(),
            block: String::new(),
            allow: String::new(),
            records: String::new(),
            watch_interval: 3,
            watch_grace: 2,
            split_dns: String::new(),
            en: false,
            guard: false,
            amoled: false,
            compact: false,
            retired_quotes: Default::default(),
            stats: true,
            animations: true,
            reconnect: true,
            retired_activity: Default::default(),
            watch_enabled: false,
            watch_stop: false,
            watch_apps: vec![],
            auto: false,
            tray: false,
            minimized: false,
            tun: true,
            system_proxy: false,
            port: 2080,
            mtu: 1400,
            lan: false,
            udp: true,
            rules: String::new(),
            bypass_apps: String::new(),
            dns: "https".into(),
            resolver: "1.1.1.1".into(),
            cache: true,
            ipv6: true,
            interval: 2,
            threads: 4,
            refresh: 0,
            startup_refresh: false,
            agent: "CyberNet/1.0.3".into(),
        }
    }
}
impl Settings {
    pub fn denied_ports(&self) -> Result<Vec<u16>> {
        if self.blocked_ports.len() > 4096 {
            return Err("blocked_ports");
        }
        let mut ports = Vec::new();
        for word in self
            .blocked_ports
            .split(|c: char| c == ',' || c.is_whitespace())
            .filter(|v| !v.is_empty())
        {
            ports.push(
                word.parse::<u16>()
                    .ok()
                    .filter(|n| *n > 0)
                    .ok_or("blocked_ports")?,
            );
        }
        ports.sort_unstable();
        ports.dedup();
        Ok(ports)
    }
    pub fn validate(&self) -> Result<()> {
        if !(1..=60).contains(&self.watch_interval)
            || !(1..=20).contains(&self.watch_grace)
            || (self.watch_enabled && self.watch_apps.is_empty())
            || self.watch_apps.len() > 256
            || self.watch_apps.iter().any(|p| {
                p.len() > 4095
                    || !p.as_bytes().first().is_some_and(u8::is_ascii_alphabetic)
                    || p.get(1..3) != Some(":/")
                    || !p.to_ascii_lowercase().ends_with(".exe")
                    || p.chars().any(char::is_control)
            })
        {
            return Err("watch_config");
        }
        if self.backup_days > 30 {
            return Err("settings");
        }
        self.denied_ports()?;
        crate::chain::validate(self)?;
        crate::listeners::validate(self)?;
        crate::policy::validate(self)?;
        if self.standby && self.guard {
            return Err("guard_settings");
        }
        if !(30..=900).contains(&self.standby_seconds) {
            return Err("settings");
        }
        if self.tun && self.system_proxy
            || self.port < 1024
            || !(1280..=9000).contains(&self.mtu)
            || !(1..=16).contains(&self.threads)
            || !matches!(self.interval, 1 | 2 | 5 | 10)
            || self.refresh > 720
            || !matches!(
                self.dns.as_str(),
                "local" | "https" | "quic" | "tls" | "udp"
            )
            || self.resolver.parse::<IpAddr>().is_err()
            || self.agent.is_empty()
            || self.agent.len() > 128
            || !self.agent.bytes().all(|b| (32..127).contains(&b))
            || self.rules.len() > 8192
            || self.bypass_apps.len() > 1024
            || self.bypass_apps.split_whitespace().any(|name| {
                name.len() > 255
                    || !name
                        .bytes()
                        .all(|c| c.is_ascii_alphanumeric() || b".-_+".contains(&c))
            })
        {
            return Err("settings");
        }
        for r in self.rules.split_whitespace() {
            if let Some((ip, bits)) = r.split_once('/') {
                let ip = ip.parse::<IpAddr>().map_err(|_| "settings")?;
                if bits.parse::<u8>().map_err(|_| "settings")? > if ip.is_ipv4() { 32 } else { 128 }
                {
                    return Err("settings");
                }
            } else if r.len() > 253
                || !r
                    .bytes()
                    .all(|x| x.is_ascii_alphanumeric() || b".-_".contains(&x))
                || !r.contains('.')
                || r.starts_with('.')
                || r.ends_with('.')
            {
                return Err("settings");
            }
        }
        Ok(())
    }
}
/// Last eight completed end-to-end probes. Never persisted.
#[derive(Clone, Copy, Default)]
pub struct Quality {
    avg: u32,
    failed: u8,
    count: u8,
}
impl Quality {
    pub fn record(&mut self, ms: i64) {
        if ms >= 0 {
            let t = ms.min(60000) as u32;
            self.avg = if self.count == self.failed.count_ones() as u8 {
                t
            } else {
                (3 * self.avg + t) / 4
            };
        }
        self.failed = (self.failed << 1) | u8::from(ms < 0);
        self.count = (self.count + 1).min(8);
    }
    pub fn score(self) -> Option<u32> {
        if self.count == 0 || self.failed & 1 != 0 {
            return None;
        }
        Some(self.avg + 1000 * self.failed.count_ones() / u32::from(self.count))
    }
}
#[derive(Clone, Serialize, Deserialize)]
pub struct Entry {
    pub id: u64,
    pub profile: Profile,
    pub group: String,
    pub favorite: bool,
    #[serde(default)]
    pub excluded: bool,
    #[serde(skip)]
    pub quality: Quality,
    #[serde(skip)]
    pub ping: Option<i64>,
}
#[derive(Clone, Default, Serialize, Deserialize)]
pub struct Card {
    #[serde(default)]
    pub usage: crate::subscription::Usage,
    #[serde(default)]
    pub history: Vec<crate::subscription::Refresh>,
    #[serde(default)]
    pub tags: String,
    #[serde(default)]
    pub hours: u64,
    #[serde(default)]
    pub agent: String,
    pub name: String,
    pub updated: u64,
    pub collapsed: bool,
    #[serde(default)]
    pub full: bool,
    pub order: u64,
}
#[derive(Clone, Default, Serialize, Deserialize)]
pub struct Data {
    #[serde(default)]
    pub presets: std::collections::BTreeMap<String, (Settings, u64)>,
    pub prefs: Settings,
    pub selected: u64,
    pub next: u64,
    pub entries: Vec<Entry>,
    #[serde(default)]
    pub device_feeds: std::collections::BTreeSet<String>,
    // Feed keys are stable opaque IDs. Entry.group links to that key, never the editable title.
    #[serde(default)]
    pub cards: std::collections::BTreeMap<String, Card>,
    #[serde(default)]
    pub manual_collapsed: bool,
    #[serde(default)]
    pub manual_full: bool,
    pub feeds: std::collections::BTreeMap<String, String>,
}
pub fn canonical_url(raw: &str) -> Result<String> {
    if raw.len() > 8192
        || raw
            .chars()
            .any(|c| c.is_control() || matches!(c, '"' | '\\'))
    {
        return Err("url");
    }
    let mut url = url::Url::parse(raw).map_err(|_| "url")?;
    if url.scheme() != "https"
        || url.host_str().is_none()
        || !url.username().is_empty()
        || url.password().is_some()
    {
        return Err("url");
    }
    url.set_fragment(None);
    Ok(url.into())
}
pub fn valid_title(s: &str) -> bool {
    !s.trim().is_empty()
        && s.chars().count() <= 80
        && !s
            .chars()
            .any(|c| c.is_control() || matches!(c,'\u{202a}'..='\u{202e}'|'\u{2066}'..='\u{2069}'))
}
impl Data {
    pub fn display_flag(&mut self, group: &str, full: bool) -> Result<&mut bool> {
        if group.is_empty() {
            return Ok(if full {
                &mut self.manual_full
            } else {
                &mut self.manual_collapsed
            });
        }
        let card = self.cards.get_mut(group).ok_or("group")?;
        Ok(if full {
            &mut card.full
        } else {
            &mut card.collapsed
        })
    }
    pub fn new_id(&self) -> Result<String> {
        loop {
            let id = format!(
                "sub-{:032x}",
                u128::from_be_bytes(crate::storage::random()?)
            );
            if !self.feeds.contains_key(&id) && !self.entries.iter().any(|e| e.group == id) {
                return Ok(id);
            }
        }
    }
    pub fn find_url(&self, url: &str) -> Option<&str> {
        self.feeds
            .iter()
            .find(|(_, u)| canonical_url(u).as_deref() == Ok(url))
            .map(|(id, _)| id.as_str())
    }
    pub fn next_order(&self) -> u64 {
        self.cards.values().map(|c| c.order).max().unwrap_or(0) + 1
    }
    pub fn unique_title(&self, base: &str) -> String {
        let mut name = base.to_string();
        let mut n = 2;
        while self.cards.values().any(|c| c.name == name) {
            name = format!("{} · {n}", base.chars().take(64).collect::<String>());
            n += 1;
        }
        name
    }
    pub fn migrate_groups(&mut self) -> Result<bool> {
        // v0.1.2 used display names as foreign keys. Keep every legacy entry, even
        // when two old subscriptions pointed to the same URL.
        let old: Vec<_> = self
            .feeds
            .keys()
            .filter(|k| !self.cards.contains_key(*k))
            .cloned()
            .collect();
        for name in &old {
            let key = self.new_id()?;
            let url = self.feeds.remove(name).ok_or("storage")?;
            self.feeds.insert(key.clone(), url);
            self.cards.insert(
                key.clone(),
                Card {
                    name: name.clone(),
                    order: self.next_order(),
                    ..Default::default()
                },
            );
            if self.device_feeds.remove(name) {
                self.device_feeds.insert(key.clone());
            }
            for entry in self.entries.iter_mut().filter(|e| e.group == *name) {
                entry.group.clone_from(&key)
            }
        }
        Ok(!old.is_empty())
    }
    pub fn rename(&mut self, id: &str, name: &str) -> Result<()> {
        let name = name.trim();
        if !valid_title(name) || self.cards.iter().any(|(k, c)| k != id && c.name == name) {
            return Err("group");
        }
        self.cards.get_mut(id).ok_or("group")?.name = name.into();
        Ok(())
    }
    pub fn remove_servers(&mut self, ids: &[u64], active: bool, manual_only: bool) -> Result<()> {
        let wanted: std::collections::HashSet<_> = ids.iter().copied().collect();
        if wanted.is_empty() || wanted.len() != ids.len() {
            return Err("select");
        }
        if active && wanted.contains(&self.selected) {
            return Err("active");
        }
        let matching = self
            .entries
            .iter()
            .filter(|e| {
                wanted.contains(&e.id) && (!manual_only || !self.feeds.contains_key(&e.group))
            })
            .count();
        if matching != wanted.len() {
            return Err("select");
        }
        self.entries.retain(|e| !wanted.contains(&e.id));
        self.normalize();
        Ok(())
    }
    pub fn remove_feed(&mut self, id: &str) -> Result<()> {
        self.feeds.remove(id).ok_or("group")?;
        self.cards.remove(id);
        self.device_feeds.remove(id);
        self.entries.retain(|e| e.group != id);
        self.normalize();
        Ok(())
    }

    pub fn current(&self) -> Result<&Entry> {
        self.entries
            .iter()
            .find(|x| x.id == self.selected)
            .ok_or("select")
    }
    pub fn normalize(&mut self) {
        if self.current().is_err() {
            self.selected = self.entries.first().map_or(0, |x| x.id)
        }
    }
    pub fn merge(
        &mut self,
        profiles: Vec<Profile>,
        group: &str,
        feed: Option<&str>,
    ) -> Result<usize> {
        if group.len() > 80
            || group.chars().any(|c| c.is_control())
            || feed.is_some() && group.is_empty()
        {
            return Err("group");
        }
        let updating = self.feeds.contains_key(group);
        if updating && feed != self.feeds.get(group).map(String::as_str)
            || !updating && feed.is_some() && self.entries.iter().any(|x| x.group == group)
        {
            return Err("group");
        }
        // A provider can publish named routes on the same endpoint. Match exact
        // aliases first so reordering or a rename cannot steal another row's ID.
        use std::collections::{HashMap, HashSet};
        // Avoid constructing a JSON outbound for plain SOCKS connections.
        fn key(p: &Profile) -> String {
            if matches!(p.kind.as_str(), "socks4" | "socks5")
                && !p.tls
                && matches!(p.transport.as_str(), "" | "tcp")
            {
                return serde_json::to_string(&(
                    &p.kind,
                    &p.server,
                    p.port,
                    &p.username,
                    &p.password,
                ))
                .expect("serializable fields");
            }
            p.outbound().to_string()
        }
        let mut known = HashMap::new();
        let mut by_endpoint = HashMap::new();
        for e in self.entries.iter().filter(|e| e.group == group) {
            let key = key(&e.profile);
            by_endpoint
                .entry(key.clone())
                .or_insert_with(Vec::new)
                .push(e);
            known.insert(
                (key, e.profile.name.as_str(), e.profile.country.as_str()),
                e,
            );
        }
        let mut seen = HashSet::with_capacity(profiles.len());
        let mut used = HashSet::with_capacity(known.len());
        let mut pending = Vec::with_capacity(profiles.len());
        for (i, profile) in profiles.iter().enumerate() {
            let endpoint = key(profile);
            let key = (endpoint, profile.name.as_str(), profile.country.as_str());
            let old = known.get(&key).copied();
            if !seen.insert(key) || (!updating && old.is_some()) {
                continue;
            }
            if let Some(e) = old {
                used.insert(e.id);
            }
            pending.push((i, old));
        }
        if pending.is_empty() {
            return Err("duplicate");
        }
        let mut add = Vec::with_capacity(pending.len());
        drop(seen);
        let mut iter = profiles.into_iter();
        let mut first = 0;
        for (index, exact) in pending {
            let profile = iter.nth(index - first).ok_or("format")?;
            first = index + 1;
            let previous = exact.or_else(|| {
                if !updating {
                    return None;
                }
                let candidates = by_endpoint.get_mut(&key(&profile))?;
                while let Some(e) = candidates.pop() {
                    if used.insert(e.id) {
                        return Some(e);
                    }
                }
                None
            });
            let (id, favorite, ping) = if let Some(e) = previous {
                (e.id, e.favorite, e.ping)
            } else {
                self.next += 1;
                (self.next, false, None)
            };
            add.push(Entry {
                id,
                profile,
                group: group.into(),
                favorite,
                excluded: previous.is_some_and(|e| e.excluded),
                quality: previous.map(|e| e.quality).unwrap_or_default(),
                ping,
            });
        }
        if let Some(url) = feed {
            if !self.cards.contains_key(group) {
                self.cards.insert(
                    group.into(),
                    Card {
                        name: group.into(),
                        order: self.next_order(),
                        ..Default::default()
                    },
                );
            }
            self.feeds.insert(group.into(), url.into());
            if self.current().is_ok_and(|e| e.group == group)
                && !add.iter().any(|e| e.id == self.selected)
            {
                self.selected = add[0].id;
            }
            self.entries.retain(|e| e.group != group)
        }
        let n = add.len();
        self.entries.extend(add);
        self.normalize();
        Ok(n)
    }
}

impl Settings {
    /// Copy an allow-listed section, leaving subscriptions and pinned IDs untouched.
    pub fn section(&self, source: &Self, section: &str) -> Result<Self> {
        let mut next = self.clone();
        macro_rules! copy_fields {
            ($($field:ident),+) => {{$(next.$field=source.$field.clone();)+}};
        }
        match section {
            "dns" => copy_fields!(
                dns,
                resolver,
                cache,
                ttl,
                secure_boot,
                fakeip,
                fake_range,
                fake_except,
                records,
                split_dns
            ),
            "filter" => copy_fields!(
                filtering,
                lists,
                block,
                allow,
                ads,
                trackers,
                telemetry,
                mining,
                analytics,
                block_journal
            ),
            "split" => copy_fields!(
                app_mode,
                last_app_mode,
                apps,
                split_sites,
                sites,
                sites_only
            ),
            "appearance" => copy_fields!(amoled, compact, animations),
            "automation" => copy_fields!(
                watch_interval,
                watch_grace,
                watch_enabled,
                watch_stop,
                watch_apps
            ),
            _ => return Err("settings"),
        }
        next.validate()?;
        Ok(next)
    }
}
#[cfg(test)]
mod section_tests {
    use super::*;
    #[test]
    fn retired_quotes_do_not_break_old_settings() {
        for enabled in [false, true] {
            let input = serde_json::json!({"quotes": enabled, "port": 2208, "stats": false});
            let loaded: Settings = serde_json::from_value(input).unwrap();
            let saved = serde_json::to_value(loaded).unwrap();
            assert!(saved.get("quotes").is_none());
            assert_eq!(saved["port"], 2208);
            assert_eq!(saved["stats"], false);
        }
        assert!(serde_json::from_str::<Settings>(r#"{"unknown_key":true}"#).is_err());
    }

    #[test]
    fn isolated_restore() {
        let old = Settings {
            amoled: true,
            ttl: 3600,
            apps: vec!["browser.exe".into()],
            tun: false,
            ..Default::default()
        };
        let saved = Settings {
            ttl: 42,
            ads: true,
            app_mode: 1,
            apps: vec!["game.exe".into()],
            ..Default::default()
        };
        let merged = old.section(&saved, "dns").unwrap();
        assert_eq!(merged.ttl, 42);
        assert!(merged.amoled && !merged.ads);
        assert_eq!(merged.apps, old.apps);
        assert!(old.section(&saved, "split").is_err());
        assert!(old.section(&saved, "guard").is_err());
    }
}
