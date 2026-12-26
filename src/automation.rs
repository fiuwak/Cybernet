use super::*;

#[derive(Default)]
pub(super) struct Watch {
    #[cfg(windows)]
    last: Option<Instant>,
    #[cfg(any(windows, test))]
    running: bool,
    #[cfg(any(windows, test))]
    missed: u8,
    pub(super) owned: bool,
}

impl App {
    pub(super) fn watch_delay(&mut self, delay: Duration) -> Duration {
        #[cfg(not(windows))]
        {
            delay
        }
        #[cfg(windows)]
        {
            if !self.data.prefs.watch_enabled || self.vault.status() != "saved" {
                self.watch = Watch::default();
                return delay;
            }
            let period = Duration::from_secs(self.data.prefs.watch_interval.into());
            if self.watch.last.is_none_or(|t| t.elapsed() >= period) {
                let paths = self.data.prefs.watch_apps.join("\n");
                unsafe extern "C" {
                    fn cybernet_watch(paths: *const u8, len: usize) -> i32;
                }
                // SAFETY: the C++ snapshot reader only borrows this UTF-8 slice for this call.
                let state = unsafe { cybernet_watch(paths.as_ptr(), paths.len()) };
                if let Err(e) = self.watch_event(state) {
                    self.info(e)
                }
                self.watch.last = Some(Instant::now());
            }
            delay
                .min(period.saturating_sub(self.watch.last.map_or(Duration::ZERO, |t| t.elapsed())))
        }
    }

    #[cfg(any(windows, test))]
    pub(super) fn watch_event(&mut self, state: i32) -> Result<()> {
        if state < 0 {
            self.watch.missed = 0;
            return Ok(());
        }
        let blocked = self.data.prefs.guard || self.deadline.is_some() || self.dns_local.is_some();
        if state == 1 {
            self.watch.missed = 0;
            if !std::mem::replace(&mut self.watch.running, true)
                && !blocked
                && self.session.is_none()
                && self.retry.is_none()
            {
                self.connect(false)?;
                self.watch.owned = true;
                self.info("watch_on");
            }
        } else if self.watch.running {
            self.watch.missed += 1;
            if self.watch.missed < self.data.prefs.watch_grace {
                return Ok(());
            }
            self.watch.missed = 0;
            self.watch.running = false;
            if std::mem::take(&mut self.watch.owned)
                && self.data.prefs.watch_stop
                && !blocked
                && (self.session.is_some() || self.retry.is_some())
            {
                self.disconnect();
                self.info("watch_off");
            }
        }
        Ok(())
    }
}
