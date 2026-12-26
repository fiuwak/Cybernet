use cybernet::{model::Settings, network::*, profile::parse};
const URI: &str = "socks5://127.0.0.1:39741";
#[test]
#[ignore = "requires sing-box"]
fn check_config() {
    let p = parse(URI).unwrap().remove(0);
    for dns in ["local", "tls", "https", "udp"] {
        let s = Settings {
            tun: true,
            bypass_apps: "local-example".into(),
            dns: dns.into(),
            rules: "10.0.0.0/8 example.org".into(),
            ..Default::default()
        };
        check(&config(&p, &s, 39749, "test").unwrap()).unwrap();
    }
}
#[test]
#[ignore = "requires sing-box"]
fn lifecycle() {
    let p = parse(URI).unwrap().remove(0);
    let s = Settings {
        port: 39742,
        tun: false,
        ..Default::default()
    };
    let mut session = Session::start(&p, &s).unwrap();
    assert!(session.alive());
    assert!(session.sample().is_ok());
    assert!(Session::start(&p, &s).is_err());
    drop(session);
    assert!(Session::start(&p, &s).is_ok());
}
