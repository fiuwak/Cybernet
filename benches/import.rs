use cybernet::{model::Data, profile::parse};
fn main() {
    let input = (0..512)
        .map(|i| format!("socks5://127.0.0.1:{}#Lab-{i}\n", 10000 + i))
        .collect::<String>();
    let start = std::time::Instant::now();
    for _ in 0..100 {
        let mut d = Data::default();
        let p = parse(std::hint::black_box(&input)).unwrap();
        assert_eq!(d.merge(p, "benchmark", None).unwrap(), 512);
        std::hint::black_box(d);
    }
    println!(
        "512 profiles parse + merge: {:.3} ms/batch",
        start.elapsed().as_secs_f64() * 10.
    );
}
