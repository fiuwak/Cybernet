//! Optional, bounded session journal. Never forward raw core output to disk or UI.
use serde_json::{Value, json};
use std::{
    collections::{HashMap, VecDeque},
    io::Read,
    sync::{Arc, Mutex},
    time::{SystemTime, UNIX_EPOCH},
};
#[derive(Default)]
struct Events {
    total: u64,
    rows: VecDeque<(u64, String, &'static str)>,
}
#[derive(Default)]
pub struct Journal(Option<Arc<Mutex<Events>>>);
impl Journal {
    pub fn report(&self, clear: bool) -> Value {
        let Some(inner) = &self.0 else {
            return json!({"event":"blocks","enabled":false});
        };
        let mut e = inner.lock().unwrap_or_else(|p| p.into_inner());
        if clear {
            *e = Events::default()
        }
        json!({"event":"blocks","enabled":true,"total":e.total,"rows":e.rows})
    }
    pub(crate) fn read(input: impl Read + Send + 'static, config: &Value) -> crate::Result<Self> {
        let events = Arc::new(Mutex::new(Events::default()));
        let output = events.clone();
        let mut reasons = HashMap::new();
        for (area, prefix) in [("route", "router"), ("dns", "dns")] {
            for (i, r) in config[area]["rules"]
                .as_array()
                .into_iter()
                .flatten()
                .enumerate()
            {
                if r["action"] != "reject" {
                    continue;
                }
                let cond = if r["type"] == "logical" {
                    &r["rules"][0]
                } else {
                    r
                };
                let reason = if cond["rule_set"] == "filters" {
                    "catalog"
                } else if cond.get("domain_suffix").is_some() {
                    "domain"
                } else {
                    continue;
                };
                reasons.insert((prefix, i), reason);
            }
        }
        std::thread::Builder::new()
            .name("block-events".into())
            .spawn(move || {
                let mut pending = HashMap::<u64, String>::new();
                lines(input, |s| {
                    let Some((id, msg)) = parse(s) else { return };
                    let host = msg
                        .strip_prefix("dns: exchange ")
                        .and_then(|v| v.split_whitespace().next())
                        .or_else(|| {
                            msg.split_once(": inbound connection to ")
                                .and_then(|(_, v)| v.rsplit_once(':').map(|x| x.0))
                        });
                    if let Some(host) = host {
                        let host = host.trim_end_matches('.');
                        pending.remove(&id);
                        if crate::policy::domain(host) && host.parse::<std::net::IpAddr>().is_err()
                        {
                            if pending.len() >= 256 {
                                pending.clear()
                            }
                            pending.insert(id, host.to_ascii_lowercase());
                        }
                        return;
                    }
                    let Some((area, rest)) = msg.split_once(": match[") else {
                        return;
                    };
                    let Some(index) = rest.split(']').next().and_then(|x| x.parse::<usize>().ok())
                    else {
                        return;
                    };
                    if !rest.ends_with(" => reject") {
                        return;
                    }
                    let Some(host) = pending.remove(&id) else {
                        return;
                    };
                    let Some(&reason) = reasons.get(&(area, index)) else {
                        return;
                    };
                    let mut e = output.lock().unwrap_or_else(|p| p.into_inner());
                    e.total = e.total.saturating_add(1);
                    if e.rows.len() == 200 {
                        e.rows.pop_back();
                    }
                    e.rows.push_front((
                        SystemTime::now()
                            .duration_since(UNIX_EPOCH)
                            .unwrap_or_default()
                            .as_secs(),
                        host,
                        reason,
                    ));
                });
            })
            .map_err(|_| "core")?;
        Ok(Self(Some(events)))
    }
}
fn parse(s: &str) -> Option<(u64, &str)> {
    let (_, s) = s.split_once("] [")?;
    let (id, msg) = s.split_once("] ")?;
    Some((id.split_whitespace().next()?.parse().ok()?, msg))
}
fn lines(mut r: impl Read, mut consume: impl FnMut(&str)) {
    let mut buf = [0; 8192];
    let mut row = Vec::with_capacity(256);
    let mut esc = false;
    while let Ok(n) = r.read(&mut buf) {
        if n == 0 {
            break;
        }
        for &b in &buf[..n] {
            match b {
                b'\n' => {
                    if row.len() < 4096
                        && let Ok(s) = std::str::from_utf8(&row)
                    {
                        consume(s)
                    }
                    row.clear();
                    esc = false;
                }
                27 => esc = true,
                _ if esc => esc = b != b'm',
                b'\r' => (),
                _ if row.len() < 4096 => row.push(b),
                _ => (),
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn bounded_and_redacted() {
        let mut raw = String::new();
        for id in 1..=230 {
            raw.push_str(&format!("INFO[0000] [{id} 0ms] inbound/mixed[mixed]: inbound connection to x{id}.test:443\nDEBUG[0000] [{id} 0ms] router: match[3] domain_suffix=x{id}.test => reject\n"));
        }
        raw.push_str("INFO[0000] [300 0ms] dns: exchange secret.example. IN A\nDEBUG[0000] [301 0ms] dns: match[3] domain_suffix=secret.example => reject\n");
        let j = Journal::read(
            std::io::Cursor::new(raw),
            &json!({"route":{"rules":[{},{},{},{"domain_suffix":"test","action":"reject"}]}}),
        )
        .unwrap();
        for _ in 0..100 {
            if j.report(false)["total"] == 230 {
                break;
            }
            std::thread::sleep(std::time::Duration::from_millis(5))
        }
        let r = j.report(false);
        assert_eq!(r["total"], 230);
        assert_eq!(r["rows"].as_array().unwrap().len(), 200);
        assert!(!r.to_string().contains("secret"));
        assert_eq!(j.report(true)["total"], 0);
    }
}
