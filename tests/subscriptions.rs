use base64::{
    Engine,
    engine::general_purpose::{STANDARD, URL_SAFE_NO_PAD},
};
use cybernet::{
    model::{Data, Settings},
    network,
    profile::{parse, parse_batch},
    storage::Vault,
};
use serde_json::json;
use std::io::Read;
fn links(n: u16) -> String {
    (0..n)
        .map(|i| format!("socks5://127.0.0.1:{}#Lab-{i:02}\r\n", 32522 + i))
        .collect()
}

#[test]
fn formats_mixed_records() {
    let raw = format!(
        "\u{feff}#title: demo\r\nbroken\r\n{}vless://bad@localhost:80",
        links(25)
    );
    let json: Vec<_> = (0..25)
        .map(|i| json!({"type":"socks5","server":"127.0.0.1","port":32522+i}))
        .chain([json!(null), json!({"port":0})])
        .collect();
    let yaml = format!(
        "proxies:\n{}  - bad\n  - port: 0\n",
        (0..25)
            .map(|i| format!(
                "  - type: socks5\n    server: localhost\n    port: {}\n",
                32522 + i
            ))
            .collect::<String>()
    );
    let wrapped = STANDARD
        .encode(&raw)
        .as_bytes()
        .chunks(72)
        .map(|s| std::str::from_utf8(s).unwrap())
        .collect::<Vec<_>>()
        .join("\n");
    for data in [
        raw.clone(),
        wrapped,
        URL_SAFE_NO_PAD.encode(&raw),
        serde_json::to_string(&json).unwrap(),
        json!({"servers":json}).to_string(),
        yaml,
    ] {
        let batch = parse_batch(&data).unwrap();
        assert_eq!((batch.profiles.len(), batch.errors), (25, 2));
    }
    assert_eq!(parse(&links(700)).unwrap().len(), 700);
}
#[test]
fn named_routes_stay_separate_and_stable() {
    let mut d = Data::default();
    let feed = Some("https://example.invalid/sub");
    let urls = (1..=25)
        .map(|i| format!("socks5://127.0.0.1:32522#Route-{i}\n"))
        .collect::<String>();
    let text = format!("{urls}{urls}");
    assert_eq!(d.merge(parse(&text).unwrap(), "Lab", feed).unwrap(), 25);
    d.entries[9].favorite = true;
    d.selected = d.entries[9].id;
    let mut p = parse(&urls).unwrap();
    p.reverse();
    d.merge(p, "Lab", feed).unwrap();
    assert_eq!(d.entries.len(), 25);
    assert_eq!(d.current().unwrap().profile.name, "Route-10");
    assert!(d.current().unwrap().favorite);
    d.merge(
        parse(&urls).unwrap(),
        "Other",
        Some("https://example.invalid/2"),
    )
    .unwrap();
    assert_eq!(d.entries.len(), 50);
}
#[test]
fn rejected_batch_does_not_replace_stored_profiles() {
    let mut d = Data::default();
    let feed = "https://example.invalid/sub";
    let url = Some(feed);
    d.merge(parse(&links(25)).unwrap(), "Lab", url).unwrap();
    let selection = d.selected;
    let batch = parse_batch("socks5://localhost:0\nvless://bad@localhost:80").unwrap();
    assert_eq!(batch.errors, 2);
    assert!(batch.profiles.is_empty());
    assert!(d.merge(batch.profiles, "Lab", url).is_err());
    assert_eq!((d.entries.len(), d.selected), (25, selection));
    assert_eq!(d.feeds["Lab"], feed);
}

#[test]
fn tun_default_and_restart() {
    let path = std::env::temp_dir().join(format!("hn-mode-{}", std::process::id()));
    let mut d = Data::default();
    let vault = Vault::open(path.clone()).unwrap();
    assert!(d.prefs.tun && vault.initial_tun() && !d.prefs.auto && !d.prefs.system_proxy);
    assert_eq!(d.prefs.interval, 2);
    std::fs::write(path.join("tun.mode"), b"0").unwrap();
    drop(vault);
    let mut vault = Vault::open(path.clone()).unwrap();
    assert!(!vault.initial_tun());
    d.prefs.tun = false;
    vault.load(&mut d).unwrap();
    drop(vault);
    let mut vault = Vault::open(path.clone()).unwrap();
    let mut next = Data::default();
    vault.load(&mut next).unwrap();
    assert!(!next.prefs.tun);
    drop(vault);
    std::fs::remove_dir_all(path).unwrap();
}
#[test]
#[ignore = "requires sing-box and loopback TLS fixture via scripts/subscription.py"]
fn tls_refresh_restart_and_connect() {
    let url = "https://127.0.0.1:32531/batch";
    let path = std::env::temp_dir().join(format!("hn-batch-{}", std::process::id()));
    let mut vault = Vault::open(path.clone()).unwrap();
    let mut d = Data::default();
    vault.load(&mut d).unwrap();
    for _ in 0..2 {
        let body = network::subscribe(url, "CyberNetLocalTest").unwrap();
        let batch = network::checked_import(&body).unwrap();
        assert_eq!((batch.profiles.len(), batch.errors), (26, 2));
        let n = d.merge(batch.profiles, "Lab", Some(url)).unwrap();
        assert_eq!((n, d.entries.len(), d.next), (25, 25, 25));
        vault.save(&d).unwrap();
    }
    drop(vault);
    let mut v = Vault::open(path.clone()).unwrap();
    let mut d = Data::default();
    v.load(&mut d).unwrap();
    assert_eq!(d.entries.len(), 25);
    assert!(d.prefs.tun);
    for (name, route, count) in [
        ("Subscription 01", "first", 25),
        ("Subscription 02", "second", 15),
    ] {
        let url = format!("https://127.0.0.1:32531/{route}");
        let batch = network::download(&url, "CyberNetLocalTest", None).unwrap();
        assert_eq!(batch.title.as_deref(), Some(name));
        assert_eq!(
            (
                batch.usage.upload,
                batch.usage.download,
                batch.usage.total,
                batch.usage.expire,
                batch.usage.suggested
            ),
            (
                Some(1200),
                Some(3550),
                Some(10000),
                Some(1900000000),
                Some(12)
            )
        );
        assert_eq!(d.merge(batch.profiles, name, Some(&url)), Ok(count));
    }
    assert!(
        network::download("https://127.0.0.1:32531/broken", "CyberNetLocalTest", None).is_err()
    );
    d.remove_feed("Lab").unwrap();
    assert_eq!(d.entries.len(), 40);
    for (group, port) in [("Subscription 01", 32522), ("Subscription 02", 32622)] {
        d.selected = d.entries.iter().find(|e| e.group == group).unwrap().id;
        let profile = &d.current().unwrap().profile;
        assert_eq!(profile.port, port);
        let session = network::Session::start(
            profile,
            &Settings {
                tun: false,
                port: 32521,
                ..Default::default()
            },
        )
        .unwrap();
        let mut sock = std::net::TcpStream::connect(("127.0.0.1", 32521)).unwrap();
        use std::io::Write;
        sock.set_read_timeout(Some(std::time::Duration::from_secs(5)))
            .unwrap();
        sock.write_all(b"GET http://127.0.0.1:32523/ HTTP/1.0\r\nHost: 127.0.0.1:32523\r\n\r\n")
            .unwrap();
        let mut s = String::new();
        sock.read_to_string(&mut s).unwrap();
        assert!(s.ends_with("CyberNet-25-ok"));
        drop(sock);
        drop(session);
    }
    drop(v);
    std::fs::remove_dir_all(path).unwrap();
}

#[test]
fn independent_cards_and_restart() {
    use cybernet::model::canonical_url;
    let path = std::env::temp_dir().join(format!("hn-cards-{}", std::process::id()));
    let mut vault = Vault::open(path.clone()).unwrap();
    let mut d = Data::default();
    vault.load(&mut d).unwrap();
    let a = d.new_id().unwrap();
    let b = d.new_id().unwrap();
    let first = "https://example.invalid/a";
    let second = "https://example.invalid/b";
    let url = canonical_url("https://EXAMPLE.invalid:443/a#name").unwrap();
    d.merge(parse(&links(25)).unwrap(), &a, Some(first))
        .unwrap();
    assert_eq!(d.find_url(&url), Some(a.as_str()));
    d.merge(parse(&links(15)).unwrap(), &b, Some(second))
        .unwrap();
    d.merge(parse(&links(1)).unwrap(), "", None).unwrap();
    d.rename(&a, "First").unwrap();
    d.rename(&b, "Second").unwrap();
    assert!(d.rename(&b, "First").is_err());
    d.cards.get_mut(&b).unwrap().collapsed = true;
    d.entries[25].favorite = true;
    d.selected = d.entries[25].id;
    let id = d.selected;
    d.merge(parse(&links(25)).unwrap(), &a, Some(first))
        .unwrap();
    vault.save(&d).unwrap();
    drop(vault);
    let mut vault = Vault::open(path.clone()).unwrap();
    let mut d = Data::default();
    vault.load(&mut d).unwrap();
    assert_eq!(d.cards.len(), 2);
    assert_eq!(d.entries.len(), 41);
    assert_eq!(d.entries.iter().filter(|e| e.group == a).count(), 25);
    assert_eq!(d.entries.iter().filter(|e| e.group == b).count(), 15);
    assert_eq!(d.cards[&a].name, "First");
    assert!(d.cards[&b].collapsed);
    d.remove_feed(&a).unwrap();
    assert!(d.current().unwrap().favorite);
    assert_eq!(d.entries.len(), 16);
    assert_eq!(id, d.selected);
    for i in 0..20 {
        let k = d.new_id().unwrap();
        d.merge(
            parse(&links(1)).unwrap(),
            &k,
            Some(&format!("https://example.invalid/sub/{i}")),
        )
        .unwrap();
    }
    assert_eq!(d.cards.len(), 21);
    drop(vault);
    std::fs::remove_dir_all(path).unwrap()
}

#[test]
fn migrate_old_password_once() {
    use chacha20poly1305::{KeyInit, XChaCha20Poly1305, XNonce, aead::Aead};
    let path = std::env::temp_dir().join(format!("hn-legacy13-{}", std::process::id()));
    let mut v = Vault::open(path.clone()).unwrap();
    let mut d = Data::default();
    let feed = "https://example.invalid/secret-token";
    d.merge(parse(&links(25)).unwrap(), "Work", Some(feed))
        .unwrap();
    d.merge(
        parse("socks5://user:pass@localhost:5555").unwrap(),
        "Local",
        None,
    )
    .unwrap();
    d.device_feeds.insert("Work".into());
    d.entries[9].favorite = true;
    d.selected = d.entries[9].id;
    d.prefs.tun = false;
    let mut old = serde_json::to_value(&d).unwrap();
    for field in ["cards", "manual_collapsed"] {
        old.as_object_mut().unwrap().remove(field);
    }
    let mut raw = b"HN01\x00".to_vec();
    raw.extend([4; 16]);
    let mut key = [0u8; 32];
    argon2::Argon2::default()
        .hash_password_into(b"old-fixture", &raw[5..], &mut key)
        .unwrap();
    let nonce = [7u8; 24];
    raw.extend(nonce);
    raw.extend(
        XChaCha20Poly1305::new((&key).into())
            .encrypt(XNonce::from_slice(&nonce), old.to_string().as_bytes())
            .unwrap(),
    );
    std::fs::write(path.join("vault"), &raw).unwrap();
    let mut next = Data::default();
    assert_eq!(v.load(&mut next), Err("migration"));
    assert_eq!(v.migrate("wrong", &mut next), Err("unlock"));
    assert!(next.entries.is_empty());
    assert_eq!(std::fs::read(path.join("vault")).unwrap(), raw);
    v.migrate("old-fixture", &mut next).unwrap();
    assert_eq!(std::fs::read(path.join("vault.pre-013")).unwrap(), raw);
    drop(v);
    let mut v = Vault::open(path.clone()).unwrap();
    let mut next = Data::default();
    v.load(&mut next).unwrap();
    let id = next.find_url(feed).unwrap();
    assert_ne!(id, "Work");
    assert!(next.device_feeds.contains(id));
    assert_eq!(next.cards[id].name, "Work");
    assert_eq!(next.current().unwrap().group, id);
    assert!(next.current().unwrap().favorite);
    assert_eq!(next.entries.len(), 26);
    assert_eq!(next.entries[25].profile.password, "pass");
    assert!(!next.prefs.tun);
    drop(v);
    std::fs::remove_dir_all(path).unwrap();
}
#[test]
fn encrypted_checkpoint() {
    let path = std::env::temp_dir().join(format!("hn-backup-{}", std::process::id()));
    let mut vault = Vault::open(path.clone()).unwrap();
    let mut d = Data::default();
    vault.load(&mut d).unwrap();
    let key = d.new_id().unwrap();
    d.merge(
        parse(&links(2)).unwrap(),
        &key,
        Some("https://example.invalid/private-url"),
    )
    .unwrap();
    d.cards.get_mut(&key).unwrap().hours = 12;
    d.prefs.ads = true;
    d.presets
        .insert("Home".into(), (d.prefs.clone(), d.selected));
    vault.save(&d).unwrap();
    vault.checkpoint(&d).unwrap();
    drop(vault);
    let mut v = Vault::open(path.clone()).unwrap();
    v.load(&mut d).unwrap();
    let copy = v.restore().unwrap();
    assert!(copy.presets["Home"].0.ads);
    assert_eq!(copy.cards[&key].hours, 12);
    let f = path.join("vault.backup");
    let mut raw = std::fs::read(&f).unwrap();
    assert!(!String::from_utf8_lossy(&raw).contains("private-url"));
    raw[54] ^= 1;
    std::fs::write(&f, raw).unwrap();
    assert!(v.restore().is_err());
    drop(v);
    std::fs::remove_dir_all(path).unwrap();
}
