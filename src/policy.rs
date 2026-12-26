use crate::{Result, model::Settings};
use serde::{Deserialize, Serialize};
use serde_json::{Value, json};
use std::net::IpAddr;
#[derive(Clone, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Rule {
    pub enabled: bool,
    pub kind: String,
    pub value: String,
    pub action: String,
}
pub(crate) fn domain(d: &str) -> bool {
    d.len() <= 253
        && d.contains('.')
        && d.split('.').all(|p| {
            !p.is_empty()
                && p.len() <= 63
                && !p.starts_with('-')
                && !p.ends_with('-')
                && p.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'-')
        })
}
pub fn domains(list: &str) -> Result<Vec<String>> {
    if list.len() > 512 * 1024 {
        return Err("size");
    }
    let mut out = Vec::new();
    for line in list.lines() {
        let line = line.split('#').next().unwrap_or("").trim();
        if line.is_empty() || line.starts_with(['!', '[']) {
            continue;
        }
        let mut words = line.split_whitespace();
        let first = words.next().ok_or("policy")?;
        let host = first.parse::<IpAddr>().is_ok();
        for raw in line.split_whitespace().skip(usize::from(host)) {
            let d = raw
                .trim_start_matches("||")
                .trim_end_matches('^')
                .trim_start_matches("*.")
                .to_ascii_lowercase();
            if host && matches!(d.as_str(), "localhost" | "ip6-localhost" | "ip6-loopback") {
                continue;
            }
            if !domain(&d) || d.parse::<IpAddr>().is_ok() {
                return Err("policy");
            }
            out.push(d);
        }
    }
    out.sort_unstable();
    out.dedup();
    Ok(out)
}
impl Rule {
    pub fn compile(&self) -> Result<Value> {
        let x = self.value.trim();
        if x.is_empty() || x.len() > 512 || x.chars().any(char::is_control) {
            return Err("policy");
        }
        let mut v = match self.kind.as_str() {
            "and" | "or" => {
                let mut children = Vec::new();
                for part in x.split(';') {
                    let part = part.trim();
                    let (kind, value) = part
                        .trim_start_matches('!')
                        .split_once('=')
                        .ok_or("policy")?;
                    if !matches!(
                        kind,
                        "domain" | "domain_suffix" | "ip_cidr" | "port" | "network"
                    ) {
                        return Err("policy");
                    }
                    let mut child = Rule {
                        enabled: true,
                        kind: kind.into(),
                        value: value.into(),
                        action: "vpn".into(),
                    }
                    .compile()?;
                    child.as_object_mut().ok_or("policy")?.remove("outbound");
                    if part.starts_with("!!") {
                        return Err("policy");
                    }
                    if part.starts_with('!') {
                        child["invert"] = json!(true);
                    }
                    children.push(child);
                }
                if children.len() < 2 {
                    return Err("policy");
                }
                json!({"type":"logical","mode":self.kind,"rules":children})
            }
            "domain_suffix" | "domain" if domain(x) => {
                json!({self.kind.clone():x.to_ascii_lowercase()})
            }
            "domain_regex" => json!({"domain_regex":x}),
            "process_path_regex" => json!({"process_path_regex":x,"inbound":"tun-in"}),
            "ip_cidr" => {
                let (ip, bits) = x
                    .split_once('/')
                    .unwrap_or((x, if x.contains(':') { "128" } else { "32" }));
                let ip = ip.parse::<IpAddr>().map_err(|_| "policy")?;
                let n = bits.parse::<u8>().map_err(|_| "policy")?;
                if n > if ip.is_ipv4() { 32 } else { 128 } {
                    return Err("policy");
                }
                json!({"ip_cidr":format!("{ip}/{n}")})
            }
            "port" => json!({"port":x.parse::<u16>().ok().filter(|n|*n!=0).ok_or("policy")?}),
            "network" if matches!(x, "tcp" | "udp") => json!({"network":x}),
            "process_name" | "process_path" => json!({"inbound":"tun-in",self.kind.clone():x}),
            _ => return Err("policy"),
        };
        match self.action.as_str() {
            "vpn" | "direct" => v["outbound"] = json!(self.action),
            tag if tag
                .strip_prefix("server:")
                .is_some_and(|id| id.parse::<u64>().is_ok_and(|n| n > 0))
                || tag
                    .strip_prefix("group:sub-")
                    .or_else(|| tag.strip_prefix("auto:sub-"))
                    .is_some_and(|id| {
                        id.len() == 32 && id.bytes().all(|c| c.is_ascii_hexdigit())
                    }) =>
            {
                v["outbound"] = json!(tag)
            }
            "reject" => v["action"] = json!("reject"),
            _ => return Err("policy"),
        };
        Ok(v)
    }
}
pub fn site_names(raw: &str) -> Result<Vec<String>> {
    if raw.len() > 128 * 1024 {
        return Err("sites");
    }
    let mut names = vec![];
    for token in raw
        .split(|c: char| c.is_whitespace() || c == ',' || c == ';')
        .filter(|v| !v.is_empty())
    {
        let host = token.trim_start_matches("*.").trim_end_matches('.');
        if host.contains(['/', ':', '@', '?', '#', '%', '\\']) {
            return Err("sites");
        }
        let Ok(url::Host::Domain(name)) = url::Host::parse(host) else {
            return Err("sites");
        };
        if !domain(&name) {
            return Err("sites");
        }
        names.push(name);
    }
    names.sort_unstable();
    names.dedup();
    Ok(names)
}
pub fn validate(s: &Settings) -> Result<()> {
    records(&s.records)?;
    let sites = site_names(&s.sites)?;
    if s.split_sites && (sites.is_empty() || s.guard) {
        return Err("sites");
    }
    crate::filters::validate(&s.lists)?;
    if s.ttl > 86400 || (s.secure_boot && !matches!(s.dns.as_str(), "https" | "tls" | "quic")) {
        return Err("dns_config");
    }
    if s.fakeip {
        domains(&s.fake_except)?;
        let (addr, bits) = s.fake_range.split_once('/').ok_or("dns_config")?;
        let addr = addr
            .parse::<std::net::Ipv4Addr>()
            .map_err(|_| "dns_config")?;
        let bits = bits.parse::<u32>().map_err(|_| "dns_config")?;
        if !s.tun
            || !(15..=24).contains(&bits)
            || u32::from(addr) >> 17 != u32::from(std::net::Ipv4Addr::new(198, 18, 0, 0)) >> 17
            || u32::from(addr) << (bits) != 0
        {
            return Err("dns_config");
        }
    }
    if s.app_mode > 2
        || s.apps.len() > 1024
        || s.apps
            .iter()
            .any(|a| a.trim().is_empty() || a.len() > 4096 || a.chars().any(char::is_control))
        || (s.app_mode != 0 && (!s.tun || s.apps.is_empty() || s.guard))
    {
        return Err("app_mode");
    }
    if !matches!(s.stack.as_str(), "system" | "mixed" | "gvisor") || s.routes.len() > 512 {
        return Err("policy");
    }
    if s.guard
        && (!cfg!(windows)
            || !s.tun
            || !s.strict
            || s.dns == "local"
            || !s.split_dns.is_empty()
            || s.lan
            || s.direct_default
            || !s.rules.is_empty()
            || !s.bypass_apps.is_empty()
            || s.routes
                .iter()
                .any(|r| r.enabled && (r.action == "direct" || r.action.contains(':'))))
    {
        return Err("guard_settings");
    }
    for d in [&s.allow, &s.block, &s.split_dns] {
        domains(d)?;
    }
    let mut seen = std::collections::BTreeSet::new();
    for r in &s.routes {
        r.compile()?;
        if r.enabled
            && ((!s.tun && r.kind.starts_with("process"))
                || !seen.insert((&r.kind, r.value.trim().to_ascii_lowercase())))
        {
            return Err("conflict");
        }
    }
    Ok(())
}
pub fn apply(s: &Settings, rules: &mut Vec<Value>) -> Result<Vec<Value>> {
    let mut dns = Vec::new();
    if s.filtering {
        let mut blocked = domains(&s.block)?;
        for (enabled, list) in [
            (
                s.ads,
                "doubleclick.net googlesyndication.com googleadservices.com adservice.google.com adnxs.com adsrvr.org adform.net advertising.com amazon-adsystem.com",
            ),
            (
                s.trackers,
                "hotjar.com clarity.ms segment.io mixpanel.com scorecardresearch.com facebook.net",
            ),
            (
                s.analytics,
                "google-analytics.com analytics.google.com mc.yandex.ru amplitude.com",
            ),
            (
                s.telemetry,
                "telemetry.microsoft.com vortex.data.microsoft.com settings-win.data.microsoft.com incoming.telemetry.mozilla.org",
            ),
            (
                s.mining,
                "coinhive.com coinimp.com minero.cc webminepool.com",
            ),
        ] {
            if enabled {
                blocked.extend(domains(list)?)
            }
        }
        if crate::filters::database(&s.lists).is_some() {
            let allow = domains(&s.allow)?;
            let mut rule = json!({"rule_set":"filters","action":"reject"});
            if !allow.is_empty() {
                rule = json!({"type":"logical","mode":"and","rules":[{"rule_set":"filters"},{"domain_suffix":allow,"invert":true}],"action":"reject"})
            }
            rules.push(rule.clone());
            dns.push(rule);
        }
        if !blocked.is_empty() {
            let allow = domains(&s.allow)?;
            let mut cond = if allow.is_empty() {
                json!({"domain_suffix":blocked})
            } else {
                json!({"type":"logical","mode":"and","rules":[{"domain_suffix":blocked},{"domain_suffix":allow,"invert":true}]})
            };
            cond["action"] = json!("reject");
            dns.push(cond.clone());
            rules.push(cond);
        }
    }
    // Explicit denials and pinned destinations take precedence over split lists.
    if s.app_mode != 0 || s.split_sites {
        for r in s
            .routes
            .iter()
            .filter(|r| r.enabled && r.action == "reject")
        {
            rules.push(r.compile()?)
        }
        for r in s
            .routes
            .iter()
            .filter(|r| r.enabled && r.action.contains(':'))
        {
            rules.push(r.compile()?)
        }
    }
    if s.split_sites {
        rules.push(json!({"domain_suffix":site_names(&s.sites)?,"outbound":if s.sites_only{"vpn"}else{"direct"}}));
    }
    if s.app_mode != 0 {
        let (paths, names): (Vec<_>, Vec<_>) = s.apps.iter().partition(|a| a.contains(['/', '\\']));
        let (chosen, other) = if s.app_mode == 1 {
            ("vpn", "direct")
        } else {
            ("direct", "vpn")
        };
        if !names.is_empty() {
            rules.push(json!({"inbound":"tun-in","process_name":names,"outbound":chosen}));
        }
        if !paths.is_empty() {
            rules.push(json!({"inbound":"tun-in","process_path":paths,"outbound":chosen}));
        }
        rules.push(json!({"inbound":"tun-in","outbound":other}));
    }
    for r in s.routes.iter().filter(|r| r.enabled) {
        rules.push(r.compile()?)
    }
    let local = domains(&s.split_dns)?;
    if !local.is_empty() {
        dns.push(json!({"domain_suffix":local,"server":"bootstrap"}))
    }
    Ok(dns)
}

/// Only accept an exact domain or an absolute Windows executable, never raw rules.
pub fn quick(s: &mut Settings, kind: &str, value: &str, action: &str) -> Result<()> {
    if kind == "domain" && domain(value) && value.parse::<IpAddr>().is_err() {
        if action == "allow" {
            if !s.filtering {
                return Err("policy");
            }
            if !domains(&s.allow)?
                .iter()
                .any(|d| d.eq_ignore_ascii_case(value))
            {
                s.allow.push('\n');
                s.allow.push_str(value);
            }
            return s.validate();
        }
    } else if !(kind == "process_path"
        && s.tun
        && value
            .as_bytes()
            .first()
            .is_some_and(u8::is_ascii_alphabetic)
        && matches!(value.get(1..3), Some(":\\") | Some(":/"))
        && value.to_ascii_lowercase().ends_with(".exe"))
    {
        return Err("policy");
    }
    if !matches!(action, "reject" | "vpn" | "direct") {
        return Err("policy");
    }
    s.routes.insert(
        0,
        Rule {
            kind: kind.into(),
            value: value.into(),
            action: action.into(),
            enabled: true,
        },
    );
    s.validate()
}

pub fn records(raw: &str) -> Result<std::collections::BTreeMap<String, Vec<IpAddr>>> {
    let mut map = std::collections::BTreeMap::<String, Vec<IpAddr>>::new();
    if raw.len() > 65536 {
        return Err("dns_records");
    }
    for token in raw.split_whitespace() {
        let (host, ip) = token.split_once('=').ok_or("dns_records")?;
        let host = host.trim_end_matches('.').to_ascii_lowercase();
        if !domain(&host) || host.parse::<IpAddr>().is_ok() {
            return Err("dns_records");
        }
        let ip = ip.parse::<IpAddr>().map_err(|_| "dns_records")?;
        let group = map.entry(host).or_default();
        if !group.contains(&ip) {
            group.push(ip);
        }
    }
    Ok(map)
}
pub fn local_records(s: &Settings, config: &mut Value) -> Result<()> {
    if s.records.trim().is_empty() {
        return Ok(());
    }
    let map = records(&s.records)?;
    let names = map.keys().collect::<Vec<_>>();
    let dns = &mut config["dns"];
    dns["servers"]
        .as_array_mut()
        .ok_or("dns_records")?
        .push(json!({"type":"hosts","tag":"static","path":[],"predefined":map}));
    let rules = dns["rules"].as_array_mut().ok_or("dns_records")?;
    let pos = rules
        .iter()
        .position(|v| v.get("server").is_some())
        .unwrap_or(rules.len());
    rules.insert(pos, json!({"domain":names,"server":"static"}));
    Ok(())
}

#[cfg(test)]
mod quick_tests {
    use super::*;
    #[test]
    fn scoped_changes() {
        let mut s = Settings {
            filtering: true,
            tun: true,
            ..Default::default()
        };
        quick(&mut s, "domain", "ads.example", "allow").unwrap();
        quick(&mut s, "domain", "ADS.example", "allow").unwrap();
        assert_eq!(domains(&s.allow).unwrap(), ["ads.example"]);
        assert!(quick(&mut s, "domain", "a.test\nb.test", "allow").is_err());
        assert!(quick(&mut s, "process_path", "browser.exe", "reject").is_err());
        quick(&mut s, "process_path", r"C:\Tools\browser.exe", "reject").unwrap();
        quick(&mut s, "domain", "work.example", "vpn").unwrap();
        assert_eq!(s.routes[0].action, "vpn");
        assert_eq!(
            quick(&mut s, "domain", "work.example", "direct"),
            Err("conflict")
        );
    }
}
