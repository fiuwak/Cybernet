//! Only numeric provider hints cross the HTTP/storage boundary. No raw headers.
use serde::{Deserialize, Serialize};

#[derive(Default, Clone, Copy, Serialize, Deserialize)]
#[serde(default)]
pub struct Usage {
    pub upload: Option<u64>,
    pub download: Option<u64>,
    pub total: Option<u64>,
    pub expire: Option<u64>,
    pub suggested: Option<u64>,
}
impl Usage {
    pub fn parse(headers: &str) -> Self {
        let mut value = Self::default();
        for line in headers.lines() {
            let Some((key, text)) = line.split_once(':') else {
                continue;
            };
            if key.eq_ignore_ascii_case("profile-update-interval") {
                value.suggested = text.trim().parse().ok().filter(|h| (1..=720).contains(h));
            }
            if !key.eq_ignore_ascii_case("subscription-userinfo") {
                continue;
            }
            for field in text.split(';') {
                let Some((name, n)) = field.split_once('=') else {
                    continue;
                };
                let Ok(v) = n.trim().parse::<u64>() else {
                    continue;
                };
                if v > 9_007_199_254_740_991 {
                    continue;
                }
                match name.trim().to_ascii_lowercase().as_str() {
                    "upload" => value.upload = Some(v),
                    "download" => value.download = Some(v),
                    "total" if v > 0 => value.total = Some(v),
                    "expire" if (1..=253402300799).contains(&v) => value.expire = Some(v),
                    _ => {}
                }
            }
        }
        value
    }
}

#[derive(Clone, Serialize, Deserialize)]
pub struct Refresh {
    pub at: u64,
    pub count: Option<usize>,
    pub added: usize,
    pub removed: usize,
    pub skipped: usize,
}
impl crate::model::Card {
    pub fn record(&mut self, entry: Refresh) {
        self.history.truncate(19);
        self.history.insert(0, entry);
    }
    pub fn next_refresh(&self, global: u64) -> Option<u64> {
        let h = if self.hours == 0 { global } else { self.hours };
        if h == 0 {
            return None;
        }
        let at = self
            .history
            .first()
            .map_or(self.updated, |r| self.updated.max(r.at));
        Some(at.saturating_add(h.saturating_mul(3600)))
    }
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn headers() {
        let h = Usage::parse(
            "sUbScRiPtIoN-Userinfo: upload=30; download=50; total=100; expire=1900000000\r\nProfile-Update-Interval: 12\r\nX-Private: ignored",
        );
        assert_eq!(
            (h.upload, h.download, h.total, h.expire, h.suggested),
            (Some(30), Some(50), Some(100), Some(1900000000), Some(12))
        );
        let bad = Usage::parse(
            "Subscription-Userinfo: upload=-7; total=0; expire=9999999999999; download=abc\nProfile-Update-Interval: 721",
        );
        assert_eq!(
            (
                bad.upload,
                bad.download,
                bad.total,
                bad.expire,
                bad.suggested
            ),
            (None, None, None, None, None)
        );
    }
    #[test]
    fn bounded() {
        let mut c = crate::model::Card::default();
        for at in 1..=50 {
            c.record(Refresh {
                at,
                count: None,
                added: 0,
                removed: 0,
                skipped: 0,
            });
        }
        assert_eq!(c.history.len(), 20);
        assert_eq!(c.next_refresh(0), None);
        assert_eq!(c.next_refresh(1), Some(3650));
        c.hours = 2;
        assert_eq!(c.next_refresh(1), Some(7250));
    }
}
