use cybernet::{model::Settings, network::probe, profile::parse};
#[test]
#[ignore = "run via python3 scripts/test_latency.py"]
fn handshake() {
    let settings = Settings {
        rules: "gstatic.com".into(),
        ..Default::default()
    };
    let profile = parse(&format!(
        "socks5://127.0.0.1:{}",
        std::env::var("HN_TEST_PORT").unwrap()
    ))
    .unwrap()
    .remove(0);
    let elapsed = probe(&profile, &settings);
    println!("Delayed SOCKS handshake and HTTPS 204: {elapsed} ms");
    assert!(elapsed >= 250);
    assert_eq!(probe(&profile, &settings), -1);
    assert_eq!(probe(&profile, &settings), -1);
}

#[test]
#[ignore = "requires sing-box and curl"]
fn silent_batch_deadline() {
    use std::{net::TcpListener, sync::atomic::AtomicBool, time::Instant};
    let listener = TcpListener::bind("127.0.0.1:0").unwrap();
    let profile = parse(&format!("socks5://{}", listener.local_addr().unwrap()))
        .unwrap()
        .remove(0);
    for batch in [true, false] {
        let now = Instant::now();
        assert_eq!(
            cybernet::network::probe_until_cancel(
                &profile,
                &Settings::default(),
                &AtomicBool::new(false),
                batch
            ),
            -1
        );
        let secs = now.elapsed().as_secs_f64();
        println!("batch={batch} silent SOCKS {secs:.3}s");
        let target = if batch { 3. } else { 6. };
        assert!((target - 0.1..target + 2.).contains(&secs));
    }
}
