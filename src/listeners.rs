use crate::{
    Result,
    model::{Entry, Settings},
};
use serde::{Deserialize, Serialize};
use serde_json::{Value, json};
use std::collections::HashSet;

#[derive(Clone, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Listener {
    pub enabled: bool,
    pub port: u16,
    pub server: u64,
    pub kind: String,
    pub user: String,
    pub password: String,
}

pub(crate) fn loops(host: &str, port: u16, s: &Settings) -> bool {
    if port != s.port && !s.listeners.iter().any(|l| l.enabled && l.port == port) {
        return false;
    }
    let host = host.trim_end_matches('.');
    host.eq_ignore_ascii_case("localhost")
        || host
            .parse::<std::net::IpAddr>()
            .is_ok_and(|ip| ip.to_canonical().is_loopback())
}

pub fn validate(s: &Settings) -> Result<()> {
    let mut ports = HashSet::from([s.port]);
    for l in &s.listeners {
        if l.port < 1024
            || l.server == 0
            || !matches!(l.kind.as_str(), "http" | "socks" | "mixed")
            || l.user.is_empty() != l.password.is_empty()
            || l.user.contains(':')
            || [&l.user, &l.password]
                .iter()
                .any(|v| v.len() > 255 || v.chars().any(char::is_control))
        {
            return Err("listener");
        }
        if l.enabled {
            if !ports.insert(l.port) {
                return Err("port");
            }
            if s.guard || !s.hops.is_empty() {
                return Err("listener_conflict");
            }
        }
    }
    Ok(())
}

pub fn attach(c: &mut Value, s: &Settings, entries: &[Entry]) -> Result<()> {
    validate(s)?;
    let mut targets = HashSet::new();
    let mut routes = Vec::new();
    for l in s.listeners.iter().filter(|l| l.enabled) {
        let tag = format!("local:{}", l.server);
        if targets.insert(l.server) {
            let p = &entries
                .iter()
                .find(|e| e.id == l.server)
                .ok_or("listener")?
                .profile;
            if p.notice().is_some() || p.kind == "wireguard" {
                return Err("listener");
            }
            let mut out = p.outbound();
            out["tag"] = json!(tag);
            c["outbounds"].as_array_mut().ok_or("core")?.push(out);
        }
        let inbound = format!("listener:{}", l.port);
        let mut v = json!({"tag":inbound,"type":l.kind,"listen":"127.0.0.1","listen_port":l.port});
        if !l.user.is_empty() {
            v["users"] = json!([{"username":l.user,"password":l.password}]);
        }
        c["inbounds"].as_array_mut().ok_or("core")?.push(v);
        routes.push(json!({"inbound":inbound,"outbound":tag}));
    }
    if routes.is_empty() {
        return Ok(());
    }
    for out in c["outbounds"].as_array().ok_or("core")? {
        if let (Some(host), Some(port)) = (out["server"].as_str(), out["server_port"].as_u64())
            && loops(host, u16::try_from(port).map_err(|_| "port")?, s)
        {
            return Err("loop");
        }
    }
    let rules = c["route"]["rules"].as_array_mut().ok_or("core")?;
    // Preserve global denials even when ordinary routing rules come first.
    let pos = rules
        .iter()
        .position(|r| r.get("outbound").is_some() && r["inbound"] != "mixed")
        .unwrap_or(rules.len());
    let mut extra: Vec<_> = rules[pos..]
        .iter()
        .filter(|r| r["action"] == "reject")
        .cloned()
        .collect();
    for r in &mut extra {
        r["inbound"] = json!(routes.iter().map(|r| &r["inbound"]).collect::<Vec<_>>());
    }
    rules.splice(pos..pos, extra.into_iter().chain(routes));
    Ok(())
}
