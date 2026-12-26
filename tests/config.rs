use base64::{Engine, engine::general_purpose::STANDARD};
use cybernet::{
    LIMIT,
    model::{Data, Settings},
    network::config,
    profile::parse,
    storage::Vault,
};
const ID: &str = "30330000-aabb-4bbc-baa1-1234567890ab";
const SOCKS: &str = "socks5://user:pa%23ss@[::1]:10080#Test%20server";
#[test]
fn uri_ipv6_and_secret() {
    let p = parse(SOCKS).unwrap().remove(0);
    assert_eq!(p.name, "Test server");
    assert_eq!(p.password, "pa#ss");
    assert_eq!(p.server, "::1");
    let p = parse("https://a:b@example.org#Work").unwrap().remove(0);
    assert_eq!(p.port, 443);
    assert_eq!(p.outbound()["tls"]["insecure"], false);
}
#[test]
fn decode_subscription() {
    let s = STANDARD.encode(format!("{SOCKS}\nhttp://127.0.0.1:18888"));
    assert_eq!(parse(&s).unwrap().len(), 2);
    let mixed = cybernet::profile::parse_batch(&format!("{SOCKS}\nbad")).unwrap();
    assert_eq!((mixed.profiles.len(), mixed.errors), (1, 1));
    assert!(parse("bad").is_err());
}
#[test]
fn modern_and_legacy_ss() {
    let a = STANDARD.encode("aes-128-gcm:password@example.org:443");
    let b = STANDARD.encode("aes-128-gcm:password");
    assert_eq!(
        parse(&format!("ss://{a}")).unwrap()[0].outbound(),
        parse(&format!("ss://{b}@example.org:443")).unwrap()[0].outbound()
    );
}
#[test]
fn transports() {
    let u = format!(
        "vless://{ID}@example.org:443?security=reality&sni=example.org&pbk=abc&sid=aa&type=grpc&serviceName=test"
    );
    let p = parse(&u).unwrap().remove(0);
    assert_eq!(p.outbound()["tls"]["reality"]["short_id"], "aa");
    assert_eq!(p.outbound()["transport"]["service_name"], "test");
    let b=STANDARD.encode(serde_json::json!({"add":"example.org","port":443,"id":ID,"net":"ws","host":"foo","tls":"tls"}).to_string());
    assert_eq!(
        parse(&format!("vmess://{b}")).unwrap()[0].outbound()["transport"]["headers"]["Host"],
        "foo"
    );
}
#[test]
fn formats() {
    let yaml = "proxies:\n  - name: Home\n    type: socks5\n    server: localhost\n    port: 3128";
    let p = parse(yaml).unwrap();
    assert_eq!(p[0].name, "Home");
    let json = serde_json::to_string(&p).unwrap();
    assert!(p == parse(&json).unwrap());
    let wg = "[Interface]\nPrivateKey = sample\nAddress = 10.1.1.2/32\n[Peer]\nPublicKey = sample\nEndpoint = [::1]:7980\nAllowedIPs = 0.0.0.0/0";
    assert_eq!(
        parse(wg).unwrap()[0].outbound()["peers"][0]["address"],
        "::1"
    );
    assert!(parse(&format!("{wg}\nPostUp = do_something")).is_err());
}
#[test]
fn reject_ambiguous_or_unsafe() {
    for x in [
        "",
        "http://host/sub?token=test",
        "trojan://pw@host:443?allowInsecure=1",
        "socks://host:0",
        "vless://bad@host:443",
        "hy2://abc@host:8443?insecure=true",
        "ss://xxx@host:80?plugin=bad",
        r#"{"type":"http","server":"host","port":3128,"insecure":true}"#,
    ] {
        assert!(parse(x).is_err(), "{x}")
    }
    assert!(parse(&format!("vless://{ID}@host:443?type=xhttp")).is_err());
    assert!(parse(&"x".repeat(LIMIT + 1)).is_err());
    assert_eq!(
        parse(&(SOCKS.to_owned() + "\n").repeat(513)).unwrap().len(),
        513
    );
}
#[test]
fn merge_atomic_and_stable() {
    let mut d = Data::default();
    let feed = Some("https://example.org/sub");
    d.merge(parse(&format!("{SOCKS}\n{SOCKS}")).unwrap(), "group", feed)
        .unwrap();
    let id = d.selected;
    d.entries[0].favorite = true;
    assert!(d.merge(vec![], "group", feed).is_err());
    assert_eq!(d.entries.len(), 1);
    d.merge(
        parse(&SOCKS.replace("Test", "Next")).unwrap(),
        "group",
        feed,
    )
    .unwrap();
    assert_eq!(id, d.selected);
    assert!(d.current().unwrap().favorite);
    assert!(
        d.merge(
            parse(SOCKS).unwrap(),
            "group",
            Some("https://other.invalid")
        )
        .is_err()
    );
}
#[test]
fn dns_routing_policy() {
    let p = parse(SOCKS).unwrap().remove(0);
    let s = Settings {
        tun: true,
        lan: true,
        ipv6: false,
        udp: false,
        rules: "10.0.0.0/8 example.org".into(),
        ..Default::default()
    };
    let v = config(&p, &s, 11111, "token").unwrap();
    assert_eq!(v["dns"]["final"], "remote");
    assert_eq!(v["dns"]["servers"][1]["detour"], "vpn");
    assert_eq!(v["inbounds"][1]["strict_route"], true);
    let rules = v["route"]["rules"].as_array().unwrap();
    assert_eq!(rules[0]["action"], "hijack-dns");
    assert_eq!(rules[0]["port"], 53);
    assert!(
        rules
            .iter()
            .any(|r| r["ip_version"] == 6 && r["action"] == "reject")
    );
    assert!(
        rules
            .iter()
            .any(|r| r["domain_suffix"][0] == "example.org" && r["outbound"] == "direct")
    );
    assert_eq!(v["route"]["final"], "vpn");
    assert_eq!(v["inbounds"][0]["listen"], "127.0.0.1");
}
#[test]
fn limits_and_conflicts() {
    for s in [
        Settings {
            mtu: 400,
            ..Default::default()
        },
        Settings {
            tun: true,
            system_proxy: true,
            ..Default::default()
        },
        Settings {
            rules: "10.0.0.1/34".into(),
            ..Default::default()
        },
        Settings {
            agent: "injected\n".into(),
            ..Default::default()
        },
    ] {
        assert!(s.validate().is_err())
    }
}
#[test]
fn vault_integrity_and_locking() {
    let path = std::env::temp_dir().join(format!(
        "hn-test-{}-{}",
        std::process::id(),
        u64::from_ne_bytes(cybernet::storage::random().unwrap())
    ));
    let mut v = Vault::open(path.clone()).unwrap();
    assert!(Vault::open(path.clone()).is_err());
    let mut d = Data::default();
    d.merge(parse(SOCKS).unwrap(), "", None).unwrap();
    v.load(&mut d).unwrap();
    drop(v);
    let file = path.join("vault");
    let mut raw = std::fs::read(&file).unwrap();
    assert!(!raw.windows(5).any(|x| x == b"pa#ss"));
    let mut v = Vault::open(path.clone()).unwrap();
    let mut d = Data::default();

    v.load(&mut d).unwrap();
    assert_eq!(d.current().unwrap().profile.password, "pa#ss");
    drop(v);
    raw[50] ^= 1;
    std::fs::write(&file, raw).unwrap();
    assert!(Vault::open(path.clone()).unwrap().load(&mut d).is_err());
    std::fs::remove_dir_all(path).unwrap();
}

#[test]
fn subscription_notices_are_not_servers() {
    let msg = "❌ Приложение не поддерживается";
    let notice = format!(
        "vless://{ID}@127.0.0.1:443#{}",
        percent_encoding::utf8_percent_encode(msg, percent_encoding::NON_ALPHANUMERIC)
    );
    for raw in [msg, &notice, &STANDARD.encode(&notice)] {
        assert_eq!(parse(raw).err(), Some("device_required"));
    }
    let raw = format!(
        "#profile-title: Example\n{notice}\nvless://{ID}@example.org:443?security=tls&type=raw#Work"
    );
    let profiles = parse(&STANDARD.encode(raw)).unwrap();
    assert_eq!(profiles.len(), 1);
    assert_eq!(profiles[0].name, "Work");
    let mut legacy = profiles[0].clone();
    legacy.name = msg.into();
    assert_eq!(
        config(&legacy, &Settings::default(), 39111, "test").err(),
        Some("device_required")
    );
    assert_eq!(
        parse("vless://bad@localhost:443#Device%20limit%20reached").err(),
        Some("device_limit")
    );
}

#[test]
fn device_consent_and_installation_id() {
    let path = std::env::temp_dir().join(format!(
        "hn-hwid-{}",
        u64::from_ne_bytes(cybernet::storage::random().unwrap())
    ));
    let mut old = serde_json::to_value(Data::default()).unwrap();
    old.as_object_mut().unwrap().remove("device_feeds");
    let mut d: Data = serde_json::from_value(old).unwrap();
    assert!(d.device_feeds.is_empty());
    let mut v = Vault::open(path.clone()).unwrap();
    assert!(!path.join("device.seed").exists());
    let id = v.device_id("https://a.example/sub/1").unwrap();
    assert_eq!(id.len(), 32);
    assert_ne!(id, v.device_id("https://b.example/sub/1").unwrap());
    assert!(v.device_id("http://a.example").is_err());
    d.device_feeds.insert("group".into());
    v.load(&mut d).unwrap();
    drop(v);
    let mut v = Vault::open(path.clone()).unwrap();
    assert_eq!(id, v.device_id("https://A.example:443/other").unwrap());
    let mut d = Data::default();
    v.load(&mut d).unwrap();
    assert!(d.device_feeds.contains("group"));
    drop(v);
    std::fs::remove_dir_all(path).unwrap();
}
