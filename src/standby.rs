//! Build an opt-in URLTest pool without touching the saved profile or TUN routes.
use crate::{
    Result,
    model::{Entry, Settings},
};
use serde_json::{Value, json};

pub fn attach(c: &mut Value, s: &Settings, entries: &[Entry], selected: u64) -> Result<bool> {
    if !s.standby {
        return Ok(false);
    }
    if s.guard {
        return Err("guard_settings");
    }
    let active = entries.iter().find(|e| e.id == selected).ok_or("select")?;
    if active.profile.kind == "wireguard" {
        return Ok(false);
    }
    let out = c["outbounds"].as_array_mut().ok_or("target")?;
    let mut tags = vec![format!("pool:{selected}")];
    for e in entries.iter().filter(|e| {
        e.favorite
            && !e.excluded
            && e.id != selected
            && e.group == active.group
            && e.profile.kind != "wireguard"
            && e.profile.notice().is_none()
    }) {
        if crate::listeners::loops(&e.profile.server, e.profile.port, s) {
            return Err("loop");
        }
        let tag = format!("pool:{}", e.id);
        let mut server = e.profile.outbound();
        server["tag"] = json!(tag);
        tags.push(tag);
        out.push(server);
    }
    if tags.len() == 1 {
        return Ok(false);
    }
    let primary = out.iter_mut().find(|o| o["tag"] == "vpn").ok_or("target")?;
    primary["tag"] = json!(tags[0]);
    out.insert(0,json!({"type":"urltest","tag":"vpn","outbounds":tags,"url":"https://www.gstatic.com/generate_204","interval":format!("{}s",s.standby_seconds),"idle_timeout":"30m","tolerance":150,"interrupt_exist_connections":false}));
    Ok(true)
}
