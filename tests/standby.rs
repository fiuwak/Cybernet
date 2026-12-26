use cybernet::{
    model::{Data, Settings},
    network,
    profile::parse,
    standby,
};

fn pool() -> Data {
    let mut d = Data {
        prefs: Settings {
            standby: true,
            tun: false,
            port: 38991,
            ..Default::default()
        },
        ..Default::default()
    };
    d.merge(parse("http://127.0.0.1:39101#First\nhttp://127.0.0.1:39102#Backup\nhttp://127.0.0.1:39103#NoStar").unwrap(),"group",Some("https://example.invalid/list")).unwrap();
    d.merge(
        parse("http://127.0.0.1:39104#Other").unwrap(),
        "other",
        Some("https://example.invalid/other"),
    )
    .unwrap();
    d.entries[1].favorite = true;
    d.entries[3].favorite = true;
    d
}
fn cfg(d: &Data) -> serde_json::Value {
    network::config(&d.current().unwrap().profile, &d.prefs, 38992, "local-test").unwrap()
}
#[test]
fn scoped() {
    let mut d = pool();
    let mut c = cfg(&d);
    assert!(standby::attach(&mut c, &d.prefs, &d.entries, d.selected).unwrap());
    assert_eq!(c["outbounds"][0]["type"], "urltest");
    assert_eq!(
        c["outbounds"][0]["outbounds"],
        serde_json::json!(["pool:1", "pool:2"])
    );
    assert!(!c.to_string().contains("39103"));
    assert!(!c.to_string().contains("39104"));
    d.entries[1].favorite = false;
    let mut c = cfg(&d);
    let old = c.clone();
    assert!(!standby::attach(&mut c, &d.prefs, &d.entries, d.selected).unwrap());
    assert_eq!(c, old);
    d.prefs.guard = true;
    assert!(d.prefs.validate().is_err());
}
#[test]
#[ignore = "uses sing-box and optionally writes a local-only fixture"]
fn core() {
    let d = pool();
    let mut c = cfg(&d);
    standby::attach(&mut c, &d.prefs, &d.entries, d.selected).unwrap();
    network::check(&c).unwrap();
    if let Ok(path) = std::env::var("HN_POOL_FIXTURE") {
        c["outbounds"][0]["url"] = serde_json::json!("http://offline.test/check");
        c["outbounds"][0]["interval"] = serde_json::json!("1s");
        std::fs::write(path, c.to_string()).unwrap();
    }
}

#[test]
fn exclusion_refresh_and_migration() {
    let mut d = pool();
    let mut legacy = serde_json::to_value(&d).unwrap();
    for entry in legacy["entries"].as_array_mut().unwrap() {
        entry.as_object_mut().unwrap().remove("excluded");
    }
    d = serde_json::from_value(legacy).unwrap();
    assert!(!d.entries[1].excluded);
    d.entries[1].excluded = true;
    d.entries[1].quality.record(55);
    d.merge(
        parse("http://127.0.0.1:39102#Renamed\nhttp://127.0.0.1:39101#First").unwrap(),
        "group",
        Some("https://example.invalid/list"),
    )
    .unwrap();
    let backup = d.entries.iter().find(|e| e.id == 2).unwrap();
    assert!(backup.excluded && backup.favorite);
    assert_eq!(backup.quality.score(), Some(55));
    let saved = serde_json::to_vec(&d).unwrap();
    let loaded: Data = serde_json::from_slice(&saved).unwrap();
    let backup = loaded.entries.iter().find(|e| e.id == 2).unwrap();
    assert!(backup.excluded && backup.favorite);
    assert_eq!(backup.quality.score(), None);
    let mut c = cfg(&loaded);
    assert!(!standby::attach(&mut c, &loaded.prefs, &loaded.entries, loaded.selected).unwrap());
}
#[test]
fn reliability_penalty_expires() {
    let mut q = cybernet::model::Quality::default();
    assert_eq!(q.score(), None);
    q.record(10);
    q.record(-3);
    assert_eq!(q.score(), None);
    q.record(10);
    assert_eq!(q.score(), Some(343));
    for _ in 0..7 {
        q.record(10);
    }
    assert_eq!(q.score(), Some(10));
}
