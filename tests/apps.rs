use cybernet::{
    model::Settings,
    network::{check, config},
    profile::parse,
};
fn policy(mode: u8) -> serde_json::Value {
    let profile = parse("socks5://127.0.0.1:39741").unwrap().remove(0);
    let s = Settings {
        app_mode: mode,
        apps: vec![
            "browser.exe".into(),
            r"C:\Program Files\Player\player.exe".into(),
        ],
        tun: true,
        filtering: true,
        ads: true,
        ..Default::default()
    };
    config(&profile, &s, 39749, "test").unwrap()
}
#[test]
fn application_modes() {
    for (mode, chosen, rest) in [(1, "vpn", "direct"), (2, "direct", "vpn")] {
        let c = policy(mode);
        let rules = c["route"]["rules"].as_array().unwrap();
        let i = rules
            .iter()
            .position(|v| v["process_name"][0] == "browser.exe")
            .unwrap();
        assert_eq!(rules[i]["outbound"], chosen);
        assert_eq!(
            rules[i + 1]["process_path"][0],
            r"C:\Program Files\Player\player.exe"
        );
        assert_eq!(rules[i + 1]["outbound"], chosen);
        assert_eq!(rules[i + 2]["inbound"], "tun-in");
        assert_eq!(rules[i + 2]["outbound"], rest);
        assert!(rules[..i].iter().any(|v| v["action"] == "reject"));
    }
    let mut s = Settings {
        app_mode: 1,
        ..Default::default()
    };
    assert!(s.validate().is_err());
    s.apps.push("app.exe".into());
    s.guard = true;
    assert!(s.validate().is_err());
    s.guard = false;
    s.tun = false;
    assert!(s.validate().is_err());
}
#[test]
#[ignore = "requires sing-box"]
fn app_core() {
    for mode in 0..3 {
        check(&policy(mode)).unwrap()
    }
}

#[test]
fn disabled_split_ignores_saved_list() {
    let c = policy(0);
    assert!(
        c["route"]["rules"]
            .as_array()
            .unwrap()
            .iter()
            .all(|rule| rule.get("process_name").is_none() && rule.get("process_path").is_none())
    );
    let settings = Settings {
        last_app_mode: 2,
        apps: vec!["browser.exe".into()],
        tun: false,
        ..Default::default()
    };
    settings.validate().unwrap();
    let saved = serde_json::to_value(settings).unwrap();
    let restored: Settings = serde_json::from_value(saved).unwrap();
    assert_eq!(restored.app_mode, 0);
    assert_eq!(restored.last_app_mode, 2);
    assert_eq!(restored.apps, ["browser.exe"]);
}
