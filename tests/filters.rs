use cybernet::{
    filters::{self, List},
    model::Settings,
    network, profile,
};
fn prefs() -> Settings {
    Settings {
        tun: true,
        secure_boot: true,
        ttl: 120,
        fakeip: true,
        fake_except: "real.example".into(),
        ..Default::default()
    }
}
fn config(s: &Settings) -> serde_json::Value {
    let p = profile::parse("socks5://127.0.0.1:39101")
        .unwrap()
        .remove(0);
    network::config(&p, s, 39102, "test").unwrap()
}
#[test]
fn dns() {
    let mut s = prefs();
    let c = config(&s);
    assert_eq!(c["dns"]["servers"][0]["type"], "https");
    assert_eq!(c["dns"]["rules"][0]["rewrite_ttl"], 120);
    assert_eq!(c["dns"]["rules"][1]["server"], "remote");
    s.fake_range = "10.0.0.0/8".into();
    assert!(s.validate().is_err());
    s = prefs();
    s.dns = "udp".into();
    assert!(s.validate().is_err());
}
#[test]
#[ignore = "sing-box"]
fn check_dns() {
    for protocol in ["https", "tls", "quic"] {
        let mut s = prefs();
        s.dns = protocol.into();
        network::check(&config(&s)).unwrap();
    }
}
#[test]
#[ignore = "HTTPS and isolated XDG_CONFIG_HOME required"]
fn catalog() {
    assert!(std::env::var_os("CYBERNET_TEST_CATALOG").is_some());
    let mut s = prefs();
    s.filtering = true;
    s.allow = "allowed.example".into();
    for url in [
        "https://raw.githubusercontent.com/hagezi/dns-blocklists/main/adblock/multi.txt",
        "https://big.oisd.nl/domainswild",
        "https://adguardteam.github.io/AdGuardSDNSFilter/Filters/filter.txt",
    ] {
        s.lists.push(List {
            url: url.into(),
            hours: 24,
            enabled: true,
        });
    }
    let res = filters::refresh(&s.lists, true);
    println!("{}", filters::status(&s.lists));
    res.unwrap();
    assert!(!filters::needed(&s.lists));
    assert!(filters::status(&s.lists)["count"].as_u64().unwrap() > 100000);
    network::check(&config(&s)).unwrap();
}
#[test]
#[ignore = "uses sing-box and loopback port 5354"]
fn local_block() {
    let s = Settings {
        records: "fixture.example=192.0.2.27 blocked.example=192.0.2.99".into(),
        filtering: true,
        block: "blocked.example".into(),
        block_journal: true,
        ..Default::default()
    };
    let mut dns = network::LocalDns::start(&s).unwrap();
    let sock = std::net::UdpSocket::bind("127.0.0.1:0").unwrap();
    sock.set_read_timeout(Some(std::time::Duration::from_secs(3)))
        .unwrap();
    let query=b"\x01\x23\x01\x00\x00\x01\x00\x00\x00\x00\x00\x00\x07blocked\x07example\x00\x00\x01\x00\x01";
    sock.send_to(query, "127.0.0.1:5354").unwrap();
    let mut reply = [0; 512];
    assert!(sock.recv(&mut reply).unwrap() >= 12);
    assert_eq!(&reply[..2], &query[..2]);
    assert_eq!(reply[3] & 15, 5);
    let mut local = *query;
    local[13..20].copy_from_slice(b"fixture");
    sock.send_to(&local[..], "127.0.0.1:5354").unwrap();
    let n = sock.recv(&mut reply).unwrap();
    assert!(reply[..n].windows(4).any(|s| s == [192, 0, 2, 27]));
    assert!(dns.alive());
    for _ in 0..50 {
        if dns.1.report(false)["total"] == 1 {
            break;
        }
        std::thread::sleep(std::time::Duration::from_millis(10));
    }
    let report = dns.1.report(false);
    assert_eq!(report["rows"][0][1], "blocked.example");
    assert_eq!(report["rows"][0][2], "domain");
    assert_eq!(dns.1.report(true)["total"], 0);
    drop(dns);
    assert!(std::net::UdpSocket::bind("127.0.0.1:5354").is_ok());
}
#[test]
#[ignore = "requires sing-box"]
fn targets() {
    use cybernet::{model::Entry, policy::Rule};
    let mut entries: Vec<_> = (1..=3)
        .map(|id| Entry {
            excluded: false,
            quality: Default::default(),
            id,
            group: "sub-00000000000000000000000000000001".into(),
            favorite: false,
            ping: Some(50 - id as i64),
            profile: profile::parse(&format!("socks5://127.0.0.1:{}", 39000 + id))
                .unwrap()
                .remove(0),
        })
        .collect();
    let mut s = prefs();
    for (kind, value, target) in [
        ("process_path_regex", "browser[.]exe$", "server:2"),
        (
            "domain_regex",
            "^work[.]example$",
            "group:sub-00000000000000000000000000000001",
        ),
    ] {
        s.routes.push(Rule {
            enabled: true,
            kind: kind.into(),
            value: value.into(),
            action: target.into(),
        });
    }
    let mut c = config(&s);
    assert!(network::attach_targets(&mut c, &s, &[]).is_err());
    network::attach_targets(&mut c, &s, &entries).unwrap();
    assert_eq!(c["outbounds"][2]["server_port"], 39002);
    assert_eq!(c["outbounds"][3]["server_port"], 39003);
    network::check(&c).unwrap();
    s.routes[1].action = "auto:sub-00000000000000000000000000000001".into();
    let mut c = config(&s);
    network::attach_targets(&mut c, &s, &entries).unwrap();
    assert_eq!(c["outbounds"][6]["type"], "urltest");
    network::check(&c).unwrap();
    entries[2].excluded = true;
    entries[1].excluded = true;
    let mut c = config(&s);
    network::attach_targets(&mut c, &s, &entries).unwrap();
    assert_eq!(c["outbounds"][2]["server_port"], 39002);
    assert_eq!(
        c["outbounds"][4]["outbounds"],
        serde_json::json!(["probe:1"])
    );
    network::check(&c).unwrap();
    entries[0].excluded = true;
    assert!(network::attach_targets(&mut config(&s), &s, &entries).is_err());
}
#[test]
#[ignore = "uses sing-box and local HTTP listeners"]
fn real_split() {
    use cybernet::{model::Entry, policy::Rule};
    use std::{
        io::{Read, Write},
        net::{TcpListener, TcpStream},
        time::Duration,
    };
    let bind = || TcpListener::bind("127.0.0.1:0").unwrap();
    let main = bind();
    let extra = bind();
    let server = |l: &TcpListener| {
        profile::parse(&format!("http://{}", l.local_addr().unwrap()))
            .unwrap()
            .remove(0)
    };
    let entries = [Entry {
        excluded: false,
        quality: Default::default(),
        id: 2,
        profile: server(&extra),
        favorite: false,
        ping: None,
        group: String::new(),
    }];
    let s = Settings {
        tun: false,
        port: bind().local_addr().unwrap().port(),
        dns: "local".into(),
        routes: vec![Rule {
            enabled: true,
            kind: "domain".into(),
            value: "second.example".into(),
            action: "server:2".into(),
        }],
        ..Default::default()
    };
    let mut session = network::Session::routed(&server(&main), &s, &entries).unwrap();
    for (host, listener) in [("second.example", extra), ("main.example", main)] {
        let mut client = TcpStream::connect(("127.0.0.1", s.port)).unwrap();
        write!(
            client,
            "CONNECT {host}:443 HTTP/1.1\r\nHost: {host}:443\r\n\r\n"
        )
        .unwrap();
        listener.set_nonblocking(true).unwrap();
        let mut stream = (0..100)
            .find_map(|_| {
                std::thread::sleep(Duration::from_millis(20));
                listener.accept().ok()
            })
            .unwrap()
            .0;
        stream.set_nonblocking(false).unwrap();
        stream
            .set_read_timeout(Some(Duration::from_secs(2)))
            .unwrap();
        let mut buf = [0; 512];
        let n = stream.read(&mut buf).unwrap();
        assert!(buf[..n].starts_with(format!("CONNECT {host}:443").as_bytes()));
        stream
            .write_all(b"HTTP/1.1 200 Connection established\r\n\r\n")
            .unwrap();
        client
            .set_read_timeout(Some(Duration::from_secs(2)))
            .unwrap();
        let n = client.read(&mut buf).unwrap();
        assert!(String::from_utf8_lossy(&buf[..n]).contains("200"));
        client.write_all(b"test").unwrap();
        stream.read_exact(&mut buf[..4]).unwrap();
        assert_eq!(&buf[..4], b"test");
        let snapshot = session.monitor().unwrap();
        let row = snapshot["rows"]
            .as_array()
            .unwrap()
            .iter()
            .find(|r| r[1] == host)
            .unwrap();
        assert_eq!(session.close_connection("../"), Err("format"));
        session.close_connection(row[10].as_str().unwrap()).unwrap();
        assert!(matches!(client.read(&mut buf), Ok(0) | Err(_)));
        assert!(session.alive());
    }
}
#[test]
fn legacy_settings() {
    use cybernet::model::{Data, Entry};
    let mut data = Data {
        selected: 8,
        next: 8,
        ..Default::default()
    };
    data.entries.push(Entry {
        excluded: false,
        quality: Default::default(),
        id: 8,
        profile: profile::parse("socks5://127.0.0.1:39101")
            .unwrap()
            .remove(0),
        favorite: true,
        ping: None,
        group: "g".into(),
    });
    data.feeds
        .insert("g".into(), "https://provider.example/list".into());
    data.prefs.apps = vec!["legacy.exe".into()];
    data.presets.insert("Work".into(), (data.prefs.clone(), 8));
    let mut raw = serde_json::to_value(&data).unwrap();
    for key in [
        "lists",
        "secure_boot",
        "fake_range",
        "fake_except",
        "fakeip",
        "ttl",
    ] {
        raw["prefs"].as_object_mut().unwrap().remove(key);
        raw["presets"]["Work"][0]
            .as_object_mut()
            .unwrap()
            .remove(key);
    }
    let loaded: Data = serde_json::from_value(raw).unwrap();
    assert_eq!(
        serde_json::to_value(loaded).unwrap(),
        serde_json::to_value(data).unwrap()
    );
}

#[test]
#[ignore = "uses sing-box and loopback proxy"]
fn journal_proxy() {
    use std::{
        io::Write,
        net::{TcpListener, TcpStream},
        time::Duration,
    };
    let bind = || TcpListener::bind("127.0.0.1:0").unwrap();
    let upstream = bind();
    let p = profile::parse(&format!("http://{}", upstream.local_addr().unwrap()))
        .unwrap()
        .remove(0);
    let mut s = Settings {
        filtering: true,
        block_journal: true,
        block: "deny.example".into(),
        port: bind().local_addr().unwrap().port(),
        tun: false,
        dns: "local".into(),
        ..Default::default()
    };
    let mut session = network::Session::start(&p, &s).unwrap();
    let request = || {
        let mut c = TcpStream::connect(("127.0.0.1", s.port)).unwrap();
        c.write_all(b"CONNECT deny.example:443 HTTP/1.1\r\nHost: deny.example:443\r\n\r\n")
            .unwrap();
        c
    };
    let c = request();
    for _ in 0..100 {
        if session.journal.report(false)["total"] == 1 {
            break;
        }
        std::thread::sleep(Duration::from_millis(10));
    }
    assert_eq!(session.journal.report(false)["rows"][0][1], "deny.example");
    upstream.set_nonblocking(true).unwrap();
    assert!(upstream.accept().is_err());
    assert!(session.pause_filter(12).is_err());
    session.pause_filter(300).unwrap();
    let paused = request();
    assert!((0..100).any(|_| {
        std::thread::sleep(Duration::from_millis(10));
        upstream.accept().is_ok()
    }));
    drop(paused);
    session.pause_filter(0).unwrap();
    let blocked = request();
    for _ in 0..100 {
        if session.journal.report(false)["total"] == 2 {
            break;
        }
        std::thread::sleep(Duration::from_millis(10));
    }
    assert_eq!(session.journal.report(false)["total"], 2);
    assert!(upstream.accept().is_err());
    drop((blocked, c, session));
    s.allow = "deny.example".into();
    let session = network::Session::start(&p, &s).unwrap();
    let _c = request();
    assert!((0..100).any(|_| {
        std::thread::sleep(Duration::from_millis(10));
        upstream.accept().is_ok()
    }));
    assert_eq!(session.journal.report(false)["total"], 0);
}

#[test]
#[ignore = "public DNS filter sources, isolated cache required"]
fn extended_catalog() {
    assert!(std::env::var_os("CYBERNET_TEST_CATALOG").is_some());
    let mut s = prefs();
    s.filtering = true;
    for line in include_str!("../ui/catalog.inc").lines() {
        if let Some(raw) = line.trim().strip_prefix("append(\"https://") {
            let url = format!("https://{}", raw.split('"').next().unwrap());
            s.lists.push(List {
                url,
                hours: 24,
                enabled: true,
            });
        }
    }
    assert_eq!(s.lists.len(), 13);
    filters::validate(&s.lists).unwrap();
    for list in &s.lists {
        let result = filters::refresh(std::slice::from_ref(list), true);
        println!("{} {:?}", list.url, result);
    }
    filters::refresh(&s.lists, false).unwrap();
    println!("{}", filters::status(&s.lists));
    network::check(&config(&s)).unwrap();
}
