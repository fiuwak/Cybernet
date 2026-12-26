use cybernet::{
    model::Settings,
    network::{Session, validate_profiles},
    profile::parse,
};
use std::io::{self, Write};
fn main() {
    let mut line = String::new();
    io::stdin().read_line(&mut line).unwrap();
    let p = parse(&line).unwrap();
    assert_eq!(p.len(), 1);
    assert_eq!(p[0].server, "127.0.0.1");
    validate_profiles(&p).unwrap();
    let mut session = Session::start(
        &p[0],
        &Settings {
            port: 32521,
            tun: false,
            ..Default::default()
        },
    )
    .unwrap();
    println!("ready");
    io::stdout().flush().unwrap();
    io::stdin().read_line(&mut line).unwrap();
    println!("{}", session.sample().unwrap());
}
