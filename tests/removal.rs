use cybernet::{model::Data, profile::parse};
#[test]
fn remove_many_is_atomic_and_manual_clear_spares_subscriptions() {
    let mut d = Data::default();
    let p = parse("socks5://127.0.0.1:31001#A\nsocks5://127.0.0.1:31002#B").unwrap();
    d.merge(p.clone(), "manual", None).unwrap();
    d.merge(p, "feed", Some("https://example.invalid/list"))
        .unwrap();
    let ids: Vec<_> = d.entries.iter().map(|e| e.id).collect();
    assert_eq!(ids.len(), 4);
    assert_eq!(d.remove_servers(&ids[..2], true, false), Err("active"));
    assert!(d.remove_servers(&ids, true, true).is_err());
    assert!(d.remove_servers(&[ids[0], 999999], false, false).is_err());
    assert_eq!(d.entries.len(), 4);
    d.remove_servers(&ids[..2], false, true).unwrap();
    assert_eq!(d.entries.len(), 2);
    assert_eq!(d.current().unwrap().group, "feed");
    d.remove_servers(&ids[2..], false, false).unwrap();
    assert_eq!(d.selected, 0);
    assert_eq!(d.feeds.len(), 1);
}
