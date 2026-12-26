use cybernet::{model::Settings, network, policy::site_names, profile::parse};
use std::net::TcpListener;
fn settings(only: bool) -> Settings {
    Settings {
        tun: true,
        split_sites: true,
        sites_only: only,
        sites: "Example.org *.example.org пример.рф".into(),
        ..Default::default()
    }
}
fn config(s: &Settings) -> serde_json::Value {
    network::config(
        &parse("socks5://127.0.0.1:39741").unwrap()[0],
        s,
        39749,
        "test",
    )
    .unwrap()
}
#[test]
fn websites() {
    assert_eq!(
        site_names(&settings(true).sites).unwrap(),
        ["example.org", "xn--e1afmkfd.xn--p1ai"]
    );
    for wrong in [
        "localhost",
        "127.0.0.1",
        "*.com",
        "https://user:pass@bad.example",
        "bad..test",
    ] {
        assert!(site_names(wrong).is_err());
    }
    for only in [false, true] {
        let mut s = settings(only);
        let c = config(&s);
        let rules = c["route"]["rules"].as_array().unwrap();
        let found = rules
            .iter()
            .find(|r| r["domain_suffix"][0] == "example.org")
            .unwrap();
        assert_eq!(found["outbound"], if only { "vpn" } else { "direct" });
        assert_eq!(c["route"]["final"], if only { "direct" } else { "vpn" });
        s.app_mode = 1;
        s.apps = vec!["app.exe".into()];
        let c = config(&s);
        let rules = c["route"]["rules"].as_array().unwrap();
        assert!(
            rules
                .iter()
                .position(|v| v.get("domain_suffix").is_some())
                .unwrap()
                < rules
                    .iter()
                    .position(|v| v.get("process_name").is_some())
                    .unwrap()
        );
        s.split_sites = false;
        assert!(!config(&s).to_string().contains("example.org"));
        s.split_sites = true;
        s.sites.clear();
        assert!(s.validate().is_err());
    }
}
#[test]
fn recovery() {
    let mut s = settings(false);
    s.tun_recovery = true;
    s.fakeip = true;
    let c = config(&s);
    assert_eq!(c["inbounds"][1]["mtu"], 1280);
    assert_eq!(c["inbounds"][1]["strict_route"], true);
    assert_eq!(c["dns"]["servers"][1]["detour"], "vpn");
    assert_eq!(c["dns"]["servers"][1]["tls"]["insecure"], false);
    assert_eq!(c["dns"]["servers"].as_array().unwrap().len(), 2);
    s.tun_recovery = false;
    let c = config(&s);
    assert_eq!(c["inbounds"][1]["mtu"], 1400);
    assert_eq!(c["dns"]["servers"][2]["type"], "fakeip");
}
#[test]
#[ignore = "sing-box"]
fn check_sites() {
    for only in [true, false] {
        let mut s = settings(only);
        for recover in [true, false] {
            s.tun_recovery = recover;
            network::check(&config(&s)).unwrap();
        }
    }
}
#[test]
#[ignore = "local sing-box with loopback HTTP proxy"]
fn subdomain_through_vpn() {
    use std::{
        io::{Read, Write},
        net::TcpStream,
        time::Duration,
    };
    let bind = || TcpListener::bind("127.0.0.1:0").unwrap();
    let listener = bind();
    let p = parse(&format!("http://{}", listener.local_addr().unwrap()))
        .unwrap()
        .remove(0);
    let s = Settings {
        tun: false,
        port: bind().local_addr().unwrap().port(),
        dns: "local".into(),
        ..settings(true)
    };
    let mut sess = network::Session::start(&p, &s).unwrap();
    let mut client = TcpStream::connect(("127.0.0.1", s.port)).unwrap();
    client
        .write_all(b"CONNECT news.example.org:443 HTTP/1.1\r\nHost: news.example.org:443\r\n\r\n")
        .unwrap();
    listener.set_nonblocking(true).unwrap();
    let mut proxy = (0..100)
        .find_map(|_| {
            std::thread::sleep(Duration::from_millis(20));
            listener.accept().ok()
        })
        .unwrap()
        .0;
    proxy
        .set_read_timeout(Some(Duration::from_secs(2)))
        .unwrap();
    let mut buf = [0; 512];
    let n = proxy.read(&mut buf).unwrap();
    assert!(buf[..n].starts_with(b"CONNECT news.example.org:443"));
    assert!(sess.alive());
}
