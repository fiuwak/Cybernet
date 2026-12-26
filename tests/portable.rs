use cybernet::{
    model::Data,
    profile::parse,
    storage::{portable_load, portable_save},
};
#[test]
fn encrypted_transfer() {
    let dir = std::env::temp_dir().join(format!("hn-portable-{}", std::process::id()));
    std::fs::create_dir(&dir).unwrap();
    let p = dir.join("sample.hnp");
    let mut d = Data::default();
    d.merge(
        parse("http://user:examplepassword@127.0.0.1:38765#Demo").unwrap(),
        "Example",
        Some("https://example.invalid/secret"),
    )
    .unwrap();
    d.entries[0].favorite = true;
    d.presets
        .insert("Home".into(), (d.prefs.clone(), d.selected));
    let pass = "new individual password";
    assert!(portable_save(&p, "short", &d).is_err());
    portable_save(&p, pass, &d).unwrap();
    let mut bytes = std::fs::read(&p).unwrap();
    assert!(!String::from_utf8_lossy(&bytes).contains("examplepassword"));
    let loaded = portable_load(&p, pass).unwrap();
    assert!(loaded.current().unwrap().favorite);
    assert_eq!(loaded.feeds.len(), 1);
    assert_eq!(loaded.presets.len(), 1);
    assert!(portable_load(&p, "wrong password").is_err());
    bytes[48] ^= 1;
    std::fs::write(&p, &bytes).unwrap();
    assert!(portable_load(&p, pass).is_err());
    std::fs::remove_dir_all(dir).unwrap();
}
