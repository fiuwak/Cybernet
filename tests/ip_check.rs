use cybernet::{
    model::Settings,
    network::{Session, ip},
    profile::parse,
};

#[test]
#[ignore = "run via python3 scripts/test_ip.py"]
fn ip_failover() {
    let profile = parse(&format!(
        "socks5://127.0.0.1:{}",
        std::env::var("HN_TEST_PORT").unwrap()
    ))
    .unwrap()
    .remove(0);
    let port = std::net::TcpListener::bind("127.0.0.1:0")
        .unwrap()
        .local_addr()
        .unwrap()
        .port();
    let settings = Settings {
        port,
        tun: false,
        system_proxy: false,
        rules: "ipify.org amazonaws.com".into(),
        ..Default::default()
    };
    let session = Session::start(&profile, &settings).unwrap();
    assert_eq!(ip(port).unwrap().to_string(), "192.0.2.15");
    assert_eq!(ip(port).unwrap().to_string(), "2001:db8::8");
    assert_eq!(ip(port), Err("ip_invalid"));
    assert_eq!(ip(port).unwrap().to_string(), "192.0.2.27");
    assert_eq!(
        cybernet::network::ip_report(port),
        Err(("ip_trust", Some("ip_http")))
    );
    drop(session);
    assert_eq!(ip(port), Err("ip_proxy"));
}
