use crate::{LIMIT, Result};
use base64::{
    Engine,
    engine::general_purpose::{STANDARD, STANDARD_NO_PAD, URL_SAFE, URL_SAFE_NO_PAD},
};
use percent_encoding::percent_decode_str;
use serde::{Deserialize, Serialize};
use serde_json::{Value, json};
use std::collections::{BTreeMap, HashSet};
use url::Url;

#[derive(Clone, Serialize, Deserialize, PartialEq, Eq, Default)]
#[serde(default, deny_unknown_fields)]
pub struct Profile {
    pub name: String,
    #[serde(rename = "type")]
    pub kind: String,
    pub server: String,
    pub port: u16,
    pub username: String,
    pub password: String,
    pub uuid: String,
    pub cipher: String,
    pub tls: bool,
    pub sni: String,
    pub transport: String,
    pub path: String,
    pub host: String,
    pub flow: String,
    pub public_key: String,
    pub short_id: String,
    pub fingerprint: String,
    pub alpn: Vec<String>,
    pub addresses: Vec<String>,
    pub allowed: Vec<String>,
    pub preshared_key: String,
    pub country: String,
}
fn decode(s: &str) -> Result<String> {
    let data = s
        .chars()
        .filter(|x| !x.is_ascii_whitespace())
        .collect::<String>();
    for e in [STANDARD, URL_SAFE, STANDARD_NO_PAD, URL_SAFE_NO_PAD] {
        if let Ok(bytes) = e.decode(&data) {
            return String::from_utf8(bytes).map_err(|_| "format");
        }
    }
    Err("format")
}
fn unescape(s: &str) -> String {
    percent_decode_str(s).decode_utf8_lossy().into_owned()
}
fn field(v: &Value, k: &str) -> String {
    match &v[k] {
        Value::String(s) => s.clone(),
        Value::Number(n) => n.to_string(),
        _ => String::new(),
    }
}
fn list(s: &str) -> Vec<String> {
    s.split(',')
        .map(str::trim)
        .filter(|x| !x.is_empty())
        .map(String::from)
        .collect()
}
fn vmess(s: &str) -> Result<Profile> {
    let v: Value = serde_json::from_str(&decode(s)?).map_err(|_| "format")?;
    if !matches!(field(&v, "aid").as_str(), "" | "0")
        || !matches!(field(&v, "type").as_str(), "" | "none")
        || !matches!(field(&v, "tls").as_str(), "" | "tls" | "none")
    {
        return Err("unsupported");
    }
    Ok(Profile {
        name: field(&v, "ps"),
        kind: "vmess".into(),
        server: field(&v, "add"),
        port: field(&v, "port").parse().map_err(|_| "format")?,
        uuid: field(&v, "id"),
        cipher: field(&v, "scy"),
        tls: field(&v, "tls") == "tls",
        sni: field(&v, "sni"),
        transport: field(&v, "net"),
        path: field(&v, "path"),
        host: field(&v, "host"),
        alpn: list(&field(&v, "alpn")),
        fingerprint: field(&v, "fp"),
        ..Default::default()
    })
}
fn uri(s: &str) -> Result<Profile> {
    if let Some(t) = s.strip_prefix("vmess://") {
        return vmess(t);
    }
    if let Some(t) = s.strip_prefix("ss://") {
        let (raw, tag) = t.split_once('#').unwrap_or((t, ""));
        if !raw.contains('@') {
            let data = decode(raw)?;
            let (creds, server) = data.rsplit_once('@').ok_or("format")?;
            return uri(&format!(
                "ss://{}@{}#{}",
                URL_SAFE_NO_PAD.encode(creds),
                server,
                tag
            ));
        }
    }
    let u = Url::parse(s).map_err(|_| "format")?;
    let mut q = BTreeMap::new();
    for (k, v) in u.query_pairs() {
        if !matches!(
            k.as_ref(),
            "type"
                | "security"
                | "sni"
                | "peer"
                | "host"
                | "path"
                | "serviceName"
                | "flow"
                | "pbk"
                | "sid"
                | "fp"
                | "alpn"
                | "encryption"
                | "insecure"
                | "allowInsecure"
                | "headerType"
                | "mode"
                | "spx"
        ) || q.insert(k, v).is_some()
        {
            return Err("unsupported");
        }
    }
    let get = |k: &str| q.get(k).map(|s| s.as_ref()).unwrap_or("");
    if !matches!(get("security"), "" | "none" | "tls" | "reality")
        || !matches!(get("headerType"), "" | "none")
        || !matches!(get("encryption"), "" | "none")
        || !matches!(get("mode"), "" | "gun")
        || ["insecure", "allowInsecure"]
            .iter()
            .any(|k| !matches!(get(k), "" | "0" | "false"))
    {
        return Err("unsupported");
    }
    if get("security") == "reality" && get("pbk").is_empty() {
        return Err("format");
    }
    let mut p = Profile {
        name: unescape(u.fragment().unwrap_or("")),
        kind: u.scheme().into(),
        server: u
            .host_str()
            .ok_or("format")?
            .trim_matches(['[', ']'])
            .into(),
        port: u.port_or_known_default().ok_or("format")?,
        tls: matches!(get("security"), "tls" | "reality"),
        transport: get("type").into(),
        sni: if get("sni").is_empty() {
            get("peer")
        } else {
            get("sni")
        }
        .into(),
        path: if get("type") == "grpc" {
            get("serviceName")
        } else {
            get("path")
        }
        .into(),
        host: get("host").into(),
        flow: get("flow").into(),
        public_key: get("pbk").into(),
        short_id: get("sid").into(),
        fingerprint: get("fp").into(),
        alpn: list(get("alpn")),
        ..Default::default()
    };
    if u.password().is_some()
        && !matches!(
            u.scheme(),
            "socks5" | "socks" | "http" | "https" | "tuic" | "ss"
        )
    {
        return Err("format");
    }
    let user = unescape(u.username());
    let pass = u.password().map(unescape).unwrap_or_default();
    match u.scheme() {
        "vless" => p.uuid = user,
        "anytls" | "trojan" | "hy2" | "hysteria2" => {
            if p.kind == "hy2" {
                p.kind = "hysteria2".into()
            }
            p.password = user;
            p.tls = true
        }
        "tuic" => {
            p.uuid = user;
            p.password = pass;
            p.tls = true
        }
        "socks4" | "socks5" | "socks" | "http" | "https" => {
            if !matches!(u.path(), "" | "/") || u.query().is_some() {
                return Err("format");
            }
            if p.kind == "socks" {
                p.kind = "socks5".into()
            }
            p.tls = p.kind == "https";
            p.username = user;
            p.password = pass
        }
        "ss" => {
            p.kind = "shadowsocks".into();
            if u.password().is_some() {
                p.cipher = user;
                p.password = pass
            } else {
                let d = decode(&user)?;
                let (cipher, pw) = d.split_once(':').ok_or("format")?;
                p.cipher = cipher.into();
                p.password = pw.into()
            }
        }
        _ => return Err("unsupported"),
    }
    Ok(p)
}
// Accept only WireGuard data fields. Never run wg-quick hooks or apply OS commands.
fn wireguard(s: &str) -> Result<Profile> {
    let mut p = Profile {
        kind: "wireguard".into(),
        ..Default::default()
    };
    let mut section = "";
    let mut seen = HashSet::new();
    for l in s.lines() {
        let l = l.split('#').next().unwrap_or("").trim();
        if l.is_empty() {
            continue;
        }
        if l.starts_with('[') {
            if !seen.insert(l) {
                return Err("format");
            }
            section = l;
            continue;
        }
        let (k, v) = l.split_once('=').ok_or("format")?;
        let v = v.trim();
        if !seen.insert(k.trim()) {
            return Err("format");
        }
        match (section, k.trim()) {
            ("[Interface]", "PrivateKey") => p.password = v.into(),
            ("[Interface]", "Address") => p.addresses = list(v),
            ("[Peer]", "PublicKey") => p.public_key = v.into(),
            ("[Peer]", "PresharedKey") => p.preshared_key = v.into(),
            ("[Peer]", "AllowedIPs") => p.allowed = list(v),
            ("[Peer]", "Endpoint") => {
                let (host, port) = v.rsplit_once(':').ok_or("format")?;
                p.server = host.trim_matches(['[', ']']).into();
                p.port = port.parse().map_err(|_| "format")?
            }
            _ => return Err("unsupported"),
        }
    }
    Ok(p)
}

impl Profile {
    pub fn notice(&self) -> Option<&'static str> {
        if self.kind == "vless" {
            provider_notice(&self.name)
        } else {
            None
        }
    }

    pub fn validate(mut self) -> Result<Self> {
        if serde_json::to_vec(&self).map_err(|_| "format")?.len() > 16384 {
            return Err("size");
        }
        if self.port == 0
            || self.server.is_empty()
            || self.server.len() > 253
            || (!self
                .server
                .bytes()
                .all(|b| b.is_ascii_alphanumeric() || b".-".contains(&b))
                && self.server.parse::<std::net::Ipv6Addr>().is_err())
        {
            return Err("format");
        }
        if self.name.is_empty() {
            self.name = self.server.clone()
        }
        if self.name.chars().count() > 100
            || self.name.chars().any(|c| {
                c.is_control() || matches!(c,'\u{202a}'..='\u{202e}'|'\u{2066}'..='\u{2069}')
            })
            || (!self.country.is_empty()
                && (self.country.len() != 2
                    || !self.country.bytes().all(|x| x.is_ascii_uppercase())))
        {
            return Err("format");
        }
        let k = self.kind.as_str();
        if !matches!(
            k,
            "vless"
                | "vmess"
                | "anytls"
                | "socks4"
                | "trojan"
                | "shadowsocks"
                | "hysteria2"
                | "tuic"
                | "socks5"
                | "http"
                | "https"
                | "wireguard"
        ) {
            return Err("unsupported");
        }
        if matches!(k, "vless" | "vmess" | "tuic")
            && (self.uuid.len() != 36
                || !self.uuid.bytes().enumerate().all(|(i, b)| {
                    if matches!(i, 8 | 13 | 18 | 23) {
                        b == b'-'
                    } else {
                        b.is_ascii_hexdigit()
                    }
                }))
        {
            return Err("format");
        }
        if matches!(
            k,
            "anytls" | "trojan" | "shadowsocks" | "hysteria2" | "tuic" | "wireguard"
        ) && self.password.is_empty()
        {
            return Err("format");
        }
        if matches!(k, "anytls" | "trojan" | "tuic" | "hysteria2" | "https") {
            self.tls = true
        }
        if self.tls
            && !matches!(
                k,
                "anytls" | "trojan" | "tuic" | "hysteria2" | "https" | "vless" | "vmess"
            )
        {
            return Err("unsupported");
        }
        if !matches!(
            self.transport.as_str(),
            "" | "tcp" | "raw" | "grpc" | "ws" | "httpupgrade" | "http"
        ) || (self.transport == "raw" && k != "vless")
            || (matches!(
                self.transport.as_str(),
                "grpc" | "ws" | "httpupgrade" | "http"
            ) && !matches!(k, "trojan" | "vless" | "vmess"))
        {
            return Err("unsupported");
        }
        if k == "shadowsocks"
            && !matches!(
                self.cipher.as_str(),
                "aes-128-gcm"
                    | "aes-192-gcm"
                    | "aes-256-gcm"
                    | "chacha20-ietf-poly1305"
                    | "xchacha20-ietf-poly1305"
                    | "2022-blake3-aes-128-gcm"
                    | "2022-blake3-aes-256-gcm"
                    | "2022-blake3-chacha20-poly1305"
            )
        {
            return Err("unsupported");
        }
        if k == "wireguard"
            && (self.addresses.is_empty() || self.public_key.is_empty() || self.allowed.is_empty())
        {
            return Err("format");
        }
        if !self.public_key.is_empty() && k != "wireguard" && (!self.tls || self.sni.is_empty()) {
            return Err("format");
        }
        if !self.flow.is_empty() && (k != "vless" || self.flow != "xtls-rprx-vision" || !self.tls) {
            return Err("unsupported");
        }
        if k == "vmess" && self.cipher.is_empty() {
            self.cipher = "auto".into()
        }
        if self.transport == "tcp" || (k == "vless" && self.transport == "raw") {
            self.transport.clear()
        }
        Ok(self)
    }
    pub fn outbound(&self) -> Value {
        let k = self.kind.as_str();
        let mut o = json!({"tag":"vpn","type":k,"server":self.server,"server_port":self.port});
        match k {
            "vless" | "vmess" => {
                o["uuid"] = json!(self.uuid);
                if k == "vmess" {
                    o["security"] = json!(self.cipher)
                } else if !self.flow.is_empty() {
                    o["flow"] = json!(self.flow)
                }
            }
            "http" | "https" | "socks4" | "socks5" => {
                o["type"] = json!(if k.starts_with("socks") {
                    "socks"
                } else {
                    "http"
                });
                if k == "socks4" {
                    o["version"] = json!("4");
                }
                if k == "socks5" {
                    o["version"] = json!("5")
                }
                o["username"] = json!(self.username);
                o["password"] = json!(self.password)
            }
            "wireguard" => {
                let mut peer = json!({"address":self.server,"port":self.port,"public_key":self.public_key,"allowed_ips":self.allowed});
                if !self.preshared_key.is_empty() {
                    peer["pre_shared_key"] = json!(self.preshared_key)
                }
                return json!({"type":"wireguard","tag":"vpn","system":false,"address":self.addresses,"private_key":self.password,"peers":[peer]});
            }
            _ => {
                o["password"] = json!(self.password);
                if k == "shadowsocks" {
                    o["method"] = json!(self.cipher)
                }
                if k == "tuic" {
                    o["uuid"] = json!(self.uuid)
                }
            }
        }
        if self.tls {
            let mut tls = json!({"enabled":true,"insecure":false});
            if !self.sni.is_empty() {
                tls["server_name"] = json!(self.sni)
            }
            if !self.alpn.is_empty() {
                tls["alpn"] = json!(self.alpn)
            }
            if !self.public_key.is_empty() {
                tls["reality"] =
                    json!({"enabled":true,"public_key":self.public_key,"short_id":self.short_id})
            }
            if !self.fingerprint.is_empty() || !self.public_key.is_empty() {
                tls["utls"] = json!({"enabled":true,"fingerprint":if self.fingerprint.is_empty(){"chrome"}else{&self.fingerprint}})
            }
            o["tls"] = tls
        }
        if matches!(self.transport.as_str(), "httpupgrade" | "http") {
            o["transport"] = json!({"type":self.transport,"path":self.path});
            if !self.host.is_empty() {
                o["transport"]["host"] = if self.transport == "http" {
                    json!([self.host])
                } else {
                    json!(self.host)
                }
            }
        }
        if self.transport == "ws" {
            o["transport"] = json!({"type":"ws","path":self.path});
            if !self.host.is_empty() {
                o["transport"]["headers"] = json!({"Host":self.host})
            }
        }
        if self.transport == "grpc" {
            o["transport"] = json!({"type":"grpc","service_name":self.path})
        }
        o
    }
}

fn provider_notice(s: &str) -> Option<&'static str> {
    if s.len() > 2048 {
        return None;
    }
    let n = s.to_lowercase();
    if [
        "лимит устройств",
        "слишком много устройств",
        "device limit reached",
        "maximum devices reached",
    ]
    .iter()
    .any(|t| n.contains(t))
    {
        return Some("device_limit");
    }
    if [
        "приложение не поддерживается",
        "клиент не поддерживается",
        "неподдерживаемое приложение",
        "app not supported",
        "application not supported",
        "unsupported client",
        "unsupported app",
        "hwid required",
        "hwid not supported",
    ]
    .iter()
    .any(|t| n.contains(t))
    {
        return Some("device_required");
    }
    None
}

#[derive(Default)]
pub struct Batch {
    pub usage: crate::subscription::Usage,
    pub title: Option<String>,
    pub profiles: Vec<Profile>,
    pub errors: usize,
    pub reason: Option<&'static str>,
}

impl Batch {
    fn push(&mut self, entry: Result<Profile>) {
        match entry.and_then(|p| match p.notice() {
            Some(e) => Err(e),
            None => p.validate(),
        }) {
            Ok(p) => self.profiles.push(p),
            Err(e) => {
                self.errors += 1;
                self.reason.get_or_insert(e);
            }
        }
    }
    pub fn require_profiles(self) -> Result<Vec<Profile>> {
        if self.profiles.is_empty() {
            Err(self.reason.unwrap_or("format"))
        } else {
            Ok(self.profiles)
        }
    }
}

fn lines(s: &str) -> impl Iterator<Item = &str> {
    s.split(['\r', '\n'])
        .map(str::trim)
        .filter(|l| !l.is_empty() && !l.starts_with('#'))
}
fn is_uri(l: &str) -> bool {
    l.split_once("://")
        .is_some_and(|(k, _)| !k.is_empty() && k.bytes().all(|b| b.is_ascii_alphanumeric()))
}
fn link(l: &str) -> Result<Profile> {
    if l.len() > 65536 {
        return Err("size");
    }
    if l.starts_with("vless://")
        && let Some((_, name)) = l.split_once('#')
        && let Some(e) = provider_notice(&unescape(name))
    {
        return Err(e);
    }
    uri(l)
}
fn object(v: Value) -> Result<Profile> {
    match v {
        Value::String(l) => link(l.trim()),
        mut entry => {
            if entry["type"] == "ss" {
                entry["type"] = json!("shadowsocks")
            }
            if entry["type"] == "socks" {
                entry["type"] = json!("socks5")
            }
            serde_json::from_value(entry).map_err(|_| "format")
        }
    }
}

pub fn provider_title(raw: &str) -> Option<String> {
    let s = raw.trim();
    if s.len() > 512 {
        return None;
    }
    let value = if let Some(b) = s.strip_prefix("base64:") {
        decode(b).ok()?
    } else {
        s.to_string()
    };
    crate::model::valid_title(value.trim()).then(|| value.trim().to_owned())
}
pub fn parse_batch(input: &str) -> Result<Batch> {
    if input.len() > LIMIT {
        return Err("size");
    }
    let s = input.trim().trim_start_matches('\u{feff}').trim();
    let mut batch = Batch::default();
    let decoded;
    let s = if !s.contains(':') && !s.starts_with(['[', '{']) {
        if let Some(e) = provider_notice(s) {
            return Err(e);
        }
        decoded = decode(s)?;
        decoded.trim().trim_start_matches('\u{feff}').trim()
    } else {
        s
    };
    batch.title = s.lines().take(12).find_map(|line| {
        let (key, value) = line.trim().strip_prefix('#')?.split_once(':')?;
        if key.eq_ignore_ascii_case("profile-title") || key.eq_ignore_ascii_case("title") {
            provider_title(value)
        } else {
            None
        }
    });
    if s.starts_with("[Interface]") {
        batch.push(wireguard(s));
    } else if !s.starts_with(['[', '{']) && lines(s).any(is_uri) {
        for line in lines(s) {
            if is_uri(line) {
                batch.push(link(line))
            } else {
                batch.push(Err(provider_notice(line).unwrap_or("format")))
            }
        }
    } else if s.starts_with('{')
        && lines(s).skip(1).any(|l| l.starts_with('{'))
        && lines(s).all(|l| l.starts_with('{') && l.ends_with('}'))
    {
        for l in lines(s) {
            batch.push(
                serde_json::from_str(l)
                    .map_err(|_| "format")
                    .and_then(object),
            )
        }
    } else {
        if !s.contains(':')
            && let Some(e) = provider_notice(s)
        {
            return Err(e);
        }
        let value: Value = if s.starts_with(['[', '{']) {
            serde_json::from_str(s).map_err(|_| "format")?
        } else {
            serde_saphyr::from_str(s).map_err(|_| "format")?
        };
        let entries = match value {
            Value::Array(a) => a,
            Value::Object(mut m)
                if !m.contains_key("type")
                    && (m.contains_key("proxies") || m.contains_key("servers")) =>
            {
                if m.contains_key("proxies") && m.contains_key("servers") {
                    return Err("format");
                }
                batch.title = ["profile-title", "title", "name"]
                    .iter()
                    .find_map(|k| provider_title(m.get(*k)?.as_str()?));
                match m.remove("proxies").or_else(|| m.remove("servers")) {
                    Some(Value::Array(a)) => a,
                    _ => return Err("format"),
                }
            }
            v => vec![v],
        };
        for v in entries {
            batch.push(object(v))
        }
    }
    if batch.profiles.is_empty() && batch.errors == 0 {
        return Err("format");
    }
    Ok(batch)
}
pub fn parse(input: &str) -> Result<Vec<Profile>> {
    parse_batch(input)?.require_profiles()
}
