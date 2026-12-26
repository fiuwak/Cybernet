//! Run in its own test process. No network, proxy or registry changes.
#![cfg(windows)]

use std::process::{Command, Stdio};
type Result<T> = std::result::Result<T, &'static str>;

#[allow(dead_code)]
#[path = "../src/win.rs"]
mod win;

#[test]
fn jobs_track_only_our_workers_and_allow_nested_containment() {
    win::init_app_group();
    assert_eq!(win::cybernet_group_member(std::process::id()), 1);
    // Keep a harmless process waiting on a private pipe. EOF terminates it
    // even when an assertion fails.
    let mut child = Command::new(std::env::current_exe().unwrap())
        .args(["--ignored", "--exact", "pipe_worker"])
        .stdin(Stdio::piped())
        .stdout(Stdio::null())
        .spawn()
        .unwrap();
    let before = win::cybernet_group_member(child.id());
    win::group_child(&child);
    let joined = win::cybernet_group_member(child.id());
    let nested = win::attach(&child);
    let after = win::cybernet_group_member(child.id());
    assert!(child.wait().unwrap().success());
    assert_eq!(before, 0);
    assert_eq!(joined, 1);
    nested.unwrap();
    assert_eq!(after, 1);
}

#[test]
#[ignore = "child of the process group test"]
fn pipe_worker() {
    std::io::copy(&mut std::io::stdin(), &mut std::io::sink()).unwrap();
}
