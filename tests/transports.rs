use cybernet::{model::Settings, network::Session, profile::parse};
#[test]
#[ignore = "run via scripts/transports.py"]
fn relay() {
    let uri = std::env::var("HN_URI").unwrap();
    let p = parse(&uri).unwrap().remove(0);
    let s = Settings {
        tun: false,
        system_proxy: false,
        port: 39884,
        lan: false,
        ..Default::default()
    };
    let mut session = Session::start(&p, &s).unwrap();
    let out = std::process::Command::new("/usr/bin/curl")
        .args([
            "-q",
            "--max-time",
            "4",
            "--noproxy",
            "",
            "--proxy",
            "socks5h://127.0.0.1:39884",
            "http://127.0.0.1:39885/",
        ])
        .output()
        .unwrap();
    assert_eq!(out.stdout, b"cybernet-test");
    assert!(session.alive());
}
