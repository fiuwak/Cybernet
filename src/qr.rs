//! Decode a single bounded grayscale image. No implicit network operations.
use crate::Result;
use base64::{Engine, engine::general_purpose::STANDARD};

pub fn decode(width: usize, height: usize, pixels: &str) -> Result<String> {
    if !(21..=1536).contains(&width)
        || !(21..=1536).contains(&height)
        || pixels.len() > 1536 * 1536 * 4 / 3
    {
        return Err("qr");
    }
    let buf = STANDARD.decode(pixels).map_err(|_| "qr")?;
    if buf.len() != width * height {
        return Err("qr");
    }
    let mut decoder = quircs::Quirc::default();
    let mut codes = decoder.identify(width, height, &buf);
    let code = codes.next().ok_or("qr")?.map_err(|_| "qr")?;
    if codes.next().is_some() {
        return Err("qr");
    }
    let s = String::from_utf8(code.decode().map_err(|_| "qr")?.payload).map_err(|_| "qr")?;
    if s.trim().is_empty() || s.contains('\0') {
        return Err("qr");
    }
    Ok(s.trim().to_owned())
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn qr_image() {
        let lines: Vec<_> = include_str!("../tests/sample.qr").lines().collect();
        let n = lines.len() * 6;
        let mut image = vec![0; n * n];
        for y in 0..n {
            for x in 0..n {
                image[y * n + x] = if lines[y / 6].as_bytes()[x / 6] == b'1' {
                    0
                } else {
                    255
                };
            }
        }
        let b = STANDARD.encode(image);
        assert_eq!(decode(n, n, &b).unwrap(), "socks5://127.0.0.1:2081#QR");
        assert!(decode(n, n - 1, &b).is_err());
        assert!(decode(usize::MAX, n, &b).is_err());
        assert!(decode(n, n, "%%").is_err());
    }
}
