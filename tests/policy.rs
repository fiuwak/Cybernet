use cybernet::{
    model::Settings,
    network::{check, config},
    policy::{Rule, domains},
    profile::parse,
};
#[test]
fn filter_import() {
    assert_eq!(
        domains("0.0.0.0 ads.test # note\n||ads.test^\n*.telemetry.test").unwrap(),
        ["ads.test", "telemetry.test"]
    );
    assert!(domains("https://ads.test/path").is_err());
}
fn sample() -> Settings {
    Settings {
        tun: true,
        filtering: true,
        ads: true,
        allow: "safe.doubleclick.net".into(),
        block: "ads.test".into(),
        split_dns: "local.test".into(),
        direct_default: true,
        routes: vec![
            Rule {
                enabled: true,
                kind: "domain_suffix".into(),
                value: "example.org".into(),
                action: "vpn".into(),
            },
            Rule {
                enabled: true,
                kind: "process_name".into(),
                value: "game.exe".into(),
                action: "reject".into(),
            },
        ],
        ..Default::default()
    }
}
#[test]
fn combined() {
    let mut s = sample();
    let p = parse("socks5://127.0.0.1:39741").unwrap().remove(0);
    let c = config(&p, &s, 39749, "test").unwrap();
    assert_eq!(c["route"]["final"], "direct");
    assert_eq!(c["dns"]["rules"][0]["rules"][1]["invert"], true);
    assert_eq!(c["dns"]["rules"][1]["server"], "bootstrap");
    s.routes.push(s.routes[0].clone());
    assert_eq!(s.validate(), Err("conflict"));
    s.routes.pop();
    s.guard = true;
    assert_eq!(s.validate(), Err("guard_settings"));
}
#[test]
#[ignore = "requires sing-box"]
fn check_combined() {
    let p = parse("socks5://127.0.0.1:39741").unwrap().remove(0);
    for dns in ["https", "tls", "quic", "udp", "local"] {
        let mut s = sample();
        s.dns = dns.into();
        let c = config(&p, &s, 39749, "test").unwrap();
        assert!(check(&c).is_ok(), "{dns}");
    }
}

#[test]
#[ignore = "local sing-box runtime"]
fn verify_traffic() {
    use std::{
        io::{Read, Write},
        net::{TcpListener, TcpStream},
        time::Duration,
    };
    let origin = TcpListener::bind("127.0.0.1:0").unwrap();
    let destination = origin.local_addr().unwrap().port();
    let free = || {
        TcpListener::bind("127.0.0.1:0")
            .unwrap()
            .local_addr()
            .unwrap()
            .port()
    };
    let port = free();
    let p = parse(&format!("http://127.0.0.1:{destination}"))
        .unwrap()
        .remove(0);
    let s = Settings {
        port,
        tun: false,
        filtering: true,
        block: "ads.test".into(),
        allow: "safe.ads.test".into(),
        dns: "local".into(),
        ..Default::default()
    };
    let mut session = cybernet::network::Session::start(&p, &s).unwrap();
    let connect = |host: &str| {
        let mut c = TcpStream::connect(("127.0.0.1", port)).unwrap();
        c.set_read_timeout(Some(Duration::from_secs(2))).unwrap();
        write!(c,"GET http://{host}:{destination}/ HTTP/1.1\r\nHost: {host}:{destination}\r\nConnection: close\r\n\r\n").unwrap();
        c
    };
    let mut rejected = connect("ads.test");
    let mut bytes = [0; 512];
    let _ = rejected.read(&mut bytes);
    origin.set_nonblocking(true).unwrap();
    assert!(origin.accept().is_err());
    let mut accepted = connect("safe.ads.test");
    for _ in 0..50 {
        if let Ok((mut stream, _)) = origin.accept() {
            stream
                .set_read_timeout(Some(Duration::from_secs(2)))
                .unwrap();
            let n = stream.read(&mut bytes).unwrap();
            assert!(bytes[..n].starts_with(b"CONNECT safe.ads.test"));
            stream
                .write_all(b"HTTP/1.1 200 Connection established\r\n\r\n")
                .unwrap();
            assert!(stream.read(&mut bytes).unwrap() > 0);
            assert!(
                !session.monitor().unwrap()["rows"]
                    .as_array()
                    .unwrap()
                    .is_empty()
            );
            stream
                .write_all(b"HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nOK")
                .unwrap();
            let mut text = String::new();
            accepted.read_to_string(&mut text).unwrap();
            assert!(text.ends_with("OK"));
            assert!(session.alive());
            return;
        }
        std::thread::sleep(Duration::from_millis(40));
    }
    panic!("allowed request failed")
}
#[test]
#[ignore = "requires sing-box"]
fn extra_protocols() {
    for uri in [
        "socks4://127.0.0.1:39741",
        "anytls://pass@127.0.0.1:443?sni=example.org",
        "trojan://pass@127.0.0.1:443?type=httpupgrade&host=example.org&path=%2Fa",
        "trojan://pass@127.0.0.1:443?type=http&host=example.org&path=%2Fa",
    ] {
        let p = parse(uri).unwrap().remove(0);
        check(&config(&p, &Settings::default(), 39749, "test").unwrap()).unwrap();
    }
}
