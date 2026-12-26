use cybernet::{model::Data, network::Session, profile::parse};
use std::{
    io::{Read, Write},
    net::{TcpListener, TcpStream},
    time::Duration,
};
fn bind() -> TcpListener {
    TcpListener::bind("127.0.0.1:0").unwrap()
}
fn fixture(a: &TcpListener, b: &TcpListener) -> Data {
    let mut d = Data::default();
    d.merge(
        parse(&format!(
            "http://{}#Entry\nhttp://{}#Exit",
            a.local_addr().unwrap(),
            b.local_addr().unwrap()
        ))
        .unwrap(),
        "",
        None,
    )
    .unwrap();
    d.selected = 2;
    d.prefs.hops = vec![1];
    d.prefs.tun = false;
    d.prefs.port = bind().local_addr().unwrap().port();
    d.prefs.dns = "local".into();
    d
}
fn accept(l: &TcpListener) -> TcpStream {
    l.set_nonblocking(true).unwrap();
    for _ in 0..100 {
        if let Ok((s, _)) = l.accept() {
            s.set_read_timeout(Some(Duration::from_secs(2))).unwrap();
            return s;
        }
        std::thread::sleep(Duration::from_millis(20))
    }
    panic!("no connection")
}
fn header(s: &mut TcpStream) -> String {
    let mut v = vec![];
    while !v.ends_with(b"\r\n\r\n") {
        let mut c = [0];
        s.read_exact(&mut c).unwrap();
        v.push(c[0]);
        assert!(v.len() < 4096)
    }
    String::from_utf8(v).unwrap()
}
fn request(port: u16) -> TcpStream {
    let mut c = TcpStream::connect(("127.0.0.1", port)).unwrap();
    c.set_read_timeout(Some(Duration::from_secs(2))).unwrap();
    c.write_all(b"CONNECT lab.invalid:443 HTTP/1.1\r\nHost: lab.invalid:443\r\n\r\n")
        .unwrap();
    c
}
#[test]
fn invalid() {
    let mut d = fixture(&bind(), &bind());
    d.prefs.hops = vec![1, 1];
    assert_eq!(d.prefs.validate(), Err("chain"));
    d.prefs.hops = vec![1];
    d.prefs.standby = true;
    assert_eq!(d.prefs.validate(), Err("chain_conflict"));
    d.prefs.standby = false;
    for id in [2, 99] {
        d.prefs.hops = vec![id];
        assert!(matches!(Session::from_data(&d), Err("chain")));
    }
}
#[test]
#[ignore = "local core"]
fn multihop() {
    let a = bind();
    let b = bind();
    let d = fixture(&a, &b);
    let _session = Session::from_data(&d).unwrap();
    let mut c = request(d.prefs.port);
    let mut first = accept(&a);
    assert!(header(&mut first).starts_with(&format!("CONNECT {} ", b.local_addr().unwrap())));
    let ok = b"HTTP/1.1 200 Connection established\r\n\r\n";
    first.write_all(ok).unwrap();
    let mut tunnel = TcpStream::connect(b.local_addr().unwrap()).unwrap();
    let mut last = accept(&b);
    let mut x = first.try_clone().unwrap();
    let mut y = tunnel.try_clone().unwrap();
    std::thread::spawn(move || {
        let _ = std::io::copy(&mut x, &mut y);
    });
    std::thread::spawn(move || {
        let _ = std::io::copy(&mut tunnel, &mut first);
    });
    assert!(header(&mut last).starts_with("CONNECT lab.invalid:443 "));
    last.write_all(ok).unwrap();
    assert!(header(&mut c).contains("200"));
    c.write_all(b"payload").unwrap();
    let mut buf = [0; 7];
    last.read_exact(&mut buf).unwrap();
    assert_eq!(&buf, b"payload");
    drop(a);
    drop(c);
    drop(last);
    let mut fail = request(d.prefs.port);
    // Mixed inbound can acknowledge CONNECT before dialing upstream.
    fail.write_all(b"payload").ok();
    let mut reply = Vec::new();
    if let Err(e) = fail.read_to_end(&mut reply) {
        assert_eq!(e.kind(), std::io::ErrorKind::ConnectionReset);
    }
    assert!(!reply.ends_with(b"payload"));
    assert!(b.accept().is_err());
}
#[test]
fn ports() {
    let mut d = fixture(&bind(), &bind());
    d.prefs.blocked_ports = "80, 80 8080".into();
    d.prefs.block_quic = true;
    let c = cybernet::network::config(&d.current().unwrap().profile, &d.prefs, 9999, "").unwrap();
    let rules = c["route"]["rules"].as_array().unwrap();
    assert!(
        rules
            .iter()
            .any(|r| r["port"] == serde_json::json!([80, 8080]) && r["action"] == "reject")
    );
    assert!(
        rules
            .iter()
            .any(|r| r["network"] == "udp" && r["port"] == 443 && r["action"] == "reject")
    );
    for invalid in ["0", "-1", "65536", "abc"] {
        d.prefs.blocked_ports = invalid.into();
        assert!(d.prefs.validate().is_err());
    }
}

#[test]
#[ignore = "local core"]
fn blocked_before_entry() {
    let a = bind();
    let b = bind();
    let mut d = fixture(&a, &b);
    d.prefs.blocked_ports = "443".into();
    let _session = Session::from_data(&d).unwrap();
    let mut stream = request(d.prefs.port);
    let mut response = Vec::new();
    if let Err(e) = stream.read_to_end(&mut response) {
        assert_eq!(e.kind(), std::io::ErrorKind::ConnectionReset);
    }
    for l in [a, b] {
        l.set_nonblocking(true).unwrap();
        assert_eq!(
            l.accept().unwrap_err().kind(),
            std::io::ErrorKind::WouldBlock
        );
    }
}
#[test]
fn legacy_and_order() {
    let mut d = fixture(&bind(), &bind());
    let mut value = serde_json::to_value(&d.prefs).unwrap();
    for key in ["blocked_ports", "block_quic", "hops"] {
        value.as_object_mut().unwrap().remove(key);
    }
    let legacy: cybernet::model::Settings = serde_json::from_value(value).unwrap();
    assert!(legacy.hops.is_empty() && !legacy.block_quic && legacy.blocked_ports.is_empty());
    assert_eq!(legacy.port, d.prefs.port);
    d.merge(parse("http://127.0.0.1:8088#Middle").unwrap(), "", None)
        .unwrap();
    d.prefs.hops = vec![3, 1];
    let p = &d.entries[1].profile;
    let mut c = cybernet::network::config(p, &d.prefs, 9999, "").unwrap();
    cybernet::chain::attach(&mut c, &d.prefs, &d.entries, p).unwrap();
    let get = |tag: &str| {
        c["outbounds"]
            .as_array()
            .unwrap()
            .iter()
            .find(|r| r["tag"] == tag)
            .unwrap()
    };
    assert_eq!(get("vpn")["detour"], "hop:1");
    assert_eq!(get("hop:1")["detour"], "hop:3");
    assert!(get("hop:3").get("detour").is_none());
}

fn endpoint(port: u16, kind: &str) -> cybernet::listeners::Listener {
    cybernet::listeners::Listener {
        enabled: true,
        port,
        kind: kind.into(),
        server: 1,
        user: "test".into(),
        password: "pass".into(),
    }
}
#[test]
fn validate_listeners() {
    let mut d = fixture(&bind(), &bind());
    d.prefs.listeners = vec![endpoint(5555, "mixed")];
    assert_eq!(d.prefs.validate(), Err("listener_conflict"));
    d.prefs.hops.clear();
    d.prefs.listeners.push(endpoint(5555, "socks"));
    assert_eq!(d.prefs.validate(), Err("port"));
    d.prefs.listeners[1].enabled = false;
    assert!(d.prefs.validate().is_ok());
    d.prefs.listeners[0].password.clear();
    assert_eq!(d.prefs.validate(), Err("listener"));
    d.prefs.listeners[0].user.clear();
    d.prefs.listeners[0].port = d.entries[0].profile.port;
    assert!(matches!(Session::from_data(&d), Err("loop")));
}
#[test]
#[ignore = "local core"]
fn independent_listeners() {
    let a = bind();
    let b = bind();
    let mut d = fixture(&a, &b);
    d.prefs.hops.clear();
    let sockets = [bind(), bind(), bind(), bind()];
    let [http, socks, mixed, off] = sockets.each_ref().map(|l| l.local_addr().unwrap().port());
    d.prefs.listeners = vec![
        endpoint(http, "http"),
        endpoint(socks, "socks"),
        endpoint(mixed, "mixed"),
        endpoint(off, "http"),
    ];
    d.prefs.listeners[3].enabled = false;
    d.prefs.listeners[2].server = 2;
    drop(sockets);
    let session = Session::from_data(&d).unwrap();
    assert!(TcpStream::connect(("127.0.0.1", off)).is_err());
    let mut denied = request(http);
    assert!(header(&mut denied).contains("407"));
    let mut bad = TcpStream::connect(("127.0.0.1", socks)).unwrap();
    bad.set_read_timeout(Some(Duration::from_secs(2))).unwrap();
    bad.write_all(b"\x05\x01\x02\x01\x04test\x04fail").unwrap();
    let mut reply = [0; 4];
    bad.read_exact(&mut reply).unwrap();
    assert_ne!(reply[3], 0);
    a.set_nonblocking(true).unwrap();
    assert!(a.accept().is_err());
    for (port, target) in [(http, &a), (mixed, &b), (socks, &a), (d.prefs.port, &b)] {
        let mut c = TcpStream::connect(("127.0.0.1", port)).unwrap();
        c.set_read_timeout(Some(Duration::from_secs(2))).unwrap();
        if port == socks {
            c.write_all(b"\x05\x01\x02\x01\x04test\x04pass").unwrap();
            c.read_exact(&mut reply).unwrap();
            assert_eq!(reply, [5, 2, 1, 0]);
            c.write_all(b"\x05\x01\x00\x03\x0blab.invalid\x01\xbb")
                .unwrap();
        } else {
            c.write_all(b"CONNECT lab.invalid:443 HTTP/1.1\r\nHost: lab.invalid:443\r\nProxy-Authorization: Basic dGVzdDpwYXNz\r\n\r\n").unwrap();
        }
        let mut upstream = accept(target);
        let h = header(&mut upstream);
        assert!(h.starts_with("CONNECT lab.invalid:443 "));
        assert!(!h.contains("dGVzdDpwYXNz"));
        upstream.write_all(b"HTTP/1.1 200 OK\r\n\r\n").unwrap();
        c.write_all(b"payload").unwrap();
        let mut data = [0; 7];
        upstream.read_exact(&mut data).unwrap();
        assert_eq!(&data, b"payload");
    }
    drop(session);
    for port in [http, socks, mixed] {
        assert!(TcpStream::connect(("127.0.0.1", port)).is_err());
    }
}

#[test]
#[ignore = "local core"]
fn compound_routes() {
    let a = bind();
    let b = bind();
    let mut d = fixture(&a, &b);
    d.prefs.hops.clear();
    for (kind, value) in [
        ("and", "domain_suffix=lab.invalid; !port=80"),
        ("or", "port=443; network=udp"),
    ] {
        d.prefs.routes = vec![cybernet::policy::Rule {
            enabled: true,
            kind: kind.into(),
            value: value.into(),
            action: "reject".into(),
        }];
        let _session = Session::from_data(&d).unwrap();
        let mut c = request(d.prefs.port);
        let mut response = Vec::new();
        if let Err(e) = c.read_to_end(&mut response) {
            assert_eq!(e.kind(), std::io::ErrorKind::ConnectionReset);
        }
        b.set_nonblocking(true).unwrap();
        assert!(b.accept().is_err());
        let mut allowed = TcpStream::connect(("127.0.0.1", d.prefs.port)).unwrap();
        allowed
            .write_all(b"CONNECT lab.invalid:80 HTTP/1.1\r\nHost: lab.invalid:80\r\n\r\n")
            .unwrap();
        assert!(header(&mut accept(&b)).starts_with("CONNECT lab.invalid:80 "));
    }
}

#[test]
fn records_validation() {
    use cybernet::policy::records;
    let map = records("Lab.test=192.0.2.1 lab.test=192.0.2.1 lab.test=::1").unwrap();
    assert_eq!(map["lab.test"].len(), 2);
    for invalid in ["lab.test", "lab.test=oops", "127.0.0.1=::1", "*.test=::1"] {
        assert!(records(invalid).is_err());
    }
}

#[test]
fn duplicate_destinations_and_loopback_aliases() {
    let mut d = fixture(&bind(), &bind());
    let p = &mut d.entries[0].profile;
    p.server = "One.Example.".into();
    let mut alias = p.clone();
    alias.server = "one.example".into();
    assert_eq!(
        cybernet::chain::endpoint(p),
        cybernet::chain::endpoint(&alias)
    );
    alias.port = alias.port.wrapping_add(1);
    assert_ne!(
        cybernet::chain::endpoint(p),
        cybernet::chain::endpoint(&alias)
    );
    d.prefs.hops.clear();
    d.prefs.standby = true;
    d.entries[0].favorite = true;
    d.entries[0].profile.server = "localhost.".into();
    d.entries[0].profile.port = d.prefs.port;
    assert!(matches!(Session::from_data(&d), Err("loop")));
    d.prefs.standby = false;
    d.prefs.listeners = vec![endpoint(2081, "http")];
    d.prefs.port = 2080;
    for name in ["LOCALHOST.", "::ffff:127.0.0.1", "127.0.0.2"] {
        d.entries[0].profile.server = name.into();
        for port in [2080, 2081] {
            d.entries[0].profile.port = port;
            assert!(matches!(Session::from_data(&d), Err("loop")));
        }
    }
}

#[test]
fn legacy_activity_is_discarded_in_settings_and_presets() {
    use serde_json::json;
    let mut snapshot = serde_json::to_value(Data::default()).unwrap();
    let mut settings = snapshot["prefs"].clone();
    settings["discord"] = json!({"enabled":true,"id":"123456789012345678","vpn":true});
    settings["port"] = json!(4200);
    snapshot["prefs"] = settings.clone();
    snapshot["presets"] = json!({"work":[settings,0]});
    let data: Data = serde_json::from_value(snapshot).unwrap();
    assert_eq!(data.prefs.port, 4200);
    assert_eq!(data.presets["work"].0.port, 4200);
    let clean = serde_json::to_value(data).unwrap();
    assert!(clean["prefs"].get("discord").is_none());
    assert!(clean["presets"]["work"][0].get("discord").is_none());
    settings["invalid_option"] = json!(true);
    assert!(serde_json::from_value::<cybernet::model::Settings>(settings).is_err());
}
