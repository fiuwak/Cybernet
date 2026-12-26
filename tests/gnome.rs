#![cfg(unix)]
use std::{
    io::{BufRead, BufReader},
    process::{Command, Stdio},
};
#[test]
#[ignore = "uses isolated GLib keyfile backend"]
fn restore_after_pipe_eof() {
    let dir = std::env::temp_dir().join(format!("hn-gnome-{}", std::process::id()));
    std::fs::create_dir_all(&dir).unwrap();
    let setup = |cmd: &str| {
        let mut c = Command::new(cmd);
        c.env("GSETTINGS_BACKEND", "keyfile")
            .env("XDG_CONFIG_HOME", &dir);
        c
    };
    let get = |schema: &str, key: &str| {
        String::from_utf8(
            setup("/usr/bin/gsettings")
                .args(["get", schema, key])
                .output()
                .unwrap()
                .stdout,
        )
        .unwrap()
    };
    let mode = "org.gnome.system.proxy";
    let mut child = setup(env!("CARGO_BIN_EXE_cybernet"))
        .args(["--proxy-lease", "31895"])
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .spawn()
        .unwrap();
    let mut s = String::new();
    BufReader::new(child.stdout.take().unwrap())
        .read_line(&mut s)
        .unwrap();
    assert_eq!(s, "ready\n");
    assert_eq!(get(mode, "mode").trim(), "'manual'");
    assert_eq!(get("org.gnome.system.proxy.http", "port").trim(), "31895");
    drop(child.stdin.take());
    assert!(child.wait().unwrap().success());
    assert_eq!(get(mode, "mode").trim(), "'none'");
    assert_eq!(get("org.gnome.system.proxy.http", "port").trim(), "8080");
    std::fs::remove_dir_all(dir).unwrap();
}
