use crate::{
    Result,
    model::{Entry, Settings},
    profile::Profile,
};
use serde_json::{Value, json};
use std::collections::HashSet;
/// Compare destinations across subscriptions, without exposing hosts to the UI.
pub fn endpoint(p: &Profile) -> (String, u16) {
    let host = p.server.trim_end_matches('.');
    let name = host.parse::<std::net::IpAddr>().map_or_else(
        |_| host.to_ascii_lowercase(),
        |ip| ip.to_canonical().to_string(),
    );
    (name, p.port)
}
pub fn validate(s: &Settings) -> Result<()> {
    if s.hops.is_empty() {
        return Ok(());
    }
    if s.hops.len() > 7
        || s.hops.contains(&0)
        || s.hops.iter().collect::<HashSet<_>>().len() != s.hops.len()
    {
        return Err("chain");
    }
    if s.guard
        || s.standby
        || s.direct_default
        || s.lan
        || s.app_mode != 0
        || s.split_sites
        || !s.rules.trim().is_empty()
        || !s.bypass_apps.trim().is_empty()
        || s.routes
            .iter()
            .any(|r| r.enabled && !matches!(r.action.as_str(), "reject" | "vpn"))
    {
        return Err("chain_conflict");
    }
    Ok(())
}
pub fn attach(c: &mut Value, s: &Settings, entries: &[Entry], exit: &Profile) -> Result<()> {
    if s.hops.is_empty() {
        return Ok(());
    }
    validate(s)?;
    let mut seen = HashSet::new();
    let mut previous = None;
    for id in s.hops.iter().copied().chain(std::iter::once(0)) {
        let p = if id == 0 {
            exit
        } else {
            &entries.iter().find(|e| e.id == id).ok_or("chain")?.profile
        };
        if !seen.insert(endpoint(p))
            || p.notice().is_some()
            || matches!(p.kind.as_str(), "wireguard" | "tuic" | "hysteria2")
        {
            return Err("chain");
        }
        if crate::listeners::loops(&p.server, p.port, s) {
            return Err("loop");
        }
        let mut node = p.outbound();
        if let Some(ref tag) = previous {
            node["detour"] = json!(tag);
        }
        let out = c["outbounds"].as_array_mut().ok_or("chain")?;
        if id == 0 {
            *out.iter_mut().find(|o| o["tag"] == "vpn").ok_or("chain")? = node;
        } else {
            let tag = format!("hop:{id}");
            node["tag"] = json!(tag);
            previous = Some(tag);
            out.push(node);
        }
    }
    Ok(())
}
