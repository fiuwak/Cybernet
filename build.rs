fn main() {
    println!("cargo:rerun-if-changed=Cargo.toml");
    println!("cargo:rerun-if-changed=assets");
    println!("cargo:rerun-if-changed=ui");
    println!("cargo:rerun-if-env-changed=QTDIR");
    let out = std::env::var("OUT_DIR").unwrap();
    std::fs::write(
        format!("{out}/icon.h"),
        format!(
            "static const char appVersion[]=\"{}\";static const char projectUrl[]=\"{}\";static const char logo[]=R\"({})\";static const char smallIcon[]=R\"({})\";",
            env!("CARGO_PKG_VERSION"),
            env!("CARGO_PKG_REPOSITORY"),
            include_str!("assets/cybernet.svg"),
            include_str!("assets/small.svg")
        ),
    )
    .unwrap();
    let mut c = cc::Build::new();
    c.include(&out)
        .cpp(true)
        .std("c++17")
        .file("ui/window.cpp")
        .flag("-Wno-unused-parameter");
    if std::env::var("CARGO_CFG_TARGET_OS").as_deref() == Ok("windows") {
        let qt = std::path::PathBuf::from(
            std::env::var_os("QTDIR").expect("Set QTDIR to the Qt 6 MinGW kit"),
        );
        let inc = qt.join("include");
        c.include(&inc);
        for name in ["QtCore", "QtGui", "QtWidgets"] {
            c.include(inc.join(name));
        }
        c.define("NOMINMAX", None)
            .define("QT_NO_DEBUG", None)
            .define("UNICODE", None)
            .define("_UNICODE", None);
        c.compile("desktop");
        println!(
            "cargo:rustc-link-search=native={}",
            qt.join("lib").display()
        );
        for lib in ["Qt6Widgets", "Qt6Gui", "Qt6Core"] {
            println!("cargo:rustc-link-lib=dylib={lib}");
        }
        let res = format!("{out}/cybernet-res.o");
        let tool = std::env::var("WINDRES").unwrap_or_else(|_| {
            if cfg!(windows) {
                "windres".into()
            } else {
                "x86_64-w64-mingw32-windres".into()
            }
        });
        assert!(
            std::process::Command::new(tool)
                .args(["assets/cybernet.rc", "-O", "coff", "-o", &res])
                .status()
                .expect("windres")
                .success()
        );
        println!("cargo:rustc-link-arg-bin=cybernet={res}");
    } else {
        c.flag("-fPIC");
        for name in ["Qt6Widgets", "Qt6Network"] {
            let p = pkg_config::Config::new()
                .cargo_metadata(false)
                .probe(name)
                .expect("install qt6-base-dev");
            c.includes(p.include_paths);
        }
        c.compile("desktop");
        for name in ["Qt6Widgets", "Qt6Network"] {
            pkg_config::probe_library(name).unwrap();
        }
    }
}
