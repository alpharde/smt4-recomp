//! Says when noclip goes on and off. The noclip itself is in
//! overrides/noclip.c, run by the game's code; see docs/NOCLIP.md.

extern "C" {
    /// whether the [Noclip] cheat has noclip on, from overrides/noclip.c.
    fn smt4_noclip_on() -> u8;
}

#[derive(Default)]
pub struct Noclip {
    was_on: bool,
}

/// what turning it on or off says.
pub fn notice(was_on: bool, on: bool) -> Option<&'static str> {
    match (was_on, on) {
        (false, true) => Some("Noclip on: D-pad Up/Down to fly"),
        (true, false) => Some("Noclip off"),
        _ => None,
    }
}

impl Noclip {
    /// a notice when it went on or off since the last frame.
    pub fn frame(&mut self) -> Option<String> {
        // SAFETY: reads a byte the game's code keeps, on the thread that
        // runs it, between frames
        let on = unsafe { smt4_noclip_on() } != 0;
        let said = notice(self.was_on, on);
        self.was_on = on;
        said.map(str::to_owned)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn tells_only_the_changes() {
        assert!(notice(false, true).unwrap().starts_with("Noclip on"));
        assert_eq!(notice(true, false), Some("Noclip off"));
        assert_eq!(notice(true, true), None);
        assert_eq!(notice(false, false), None);
    }
}
