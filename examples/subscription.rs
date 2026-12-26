use cybernet::{network::subscribe, profile::parse};
fn main() {
    let base = "https://127.0.0.1:32531";
    let get = |path: &str| subscribe(&format!("{base}/{path}"), "CyberNetLocalTest");
    let data = get("valid").expect("local HTTPS");
    assert_eq!(parse(&data).unwrap().len(), 1);
    let opt = cybernet::network::device_subscription(
        &format!("{base}/device"),
        "CyberNetLocalTest",
        &"a".repeat(32),
    )
    .unwrap();
    assert_eq!(data, opt);
    assert_eq!(get("old").err(), Some("device_required"));
    assert_eq!(get("full").err(), Some("device_limit"));
    for path in ["oversize", "redirect", "failure"] {
        assert!(get(path).is_err())
    }
}
