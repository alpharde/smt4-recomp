//! sdds4, recompiled ahead of time by 3dsrecomp and run by Zakuro. it
//! still reads the game for everything but the code, so it takes the path
//! to a copy of it the way Zakuro does.

use std::ffi::{c_void, CStr};
use std::os::raw::c_char;
use std::ptr::addr_of;

use zakuro::{GameOverlay, Memory, OverlayText};

mod alignment;
mod noclip;

extern "C" {
    static recomp_abi: u32;
    static recomp_entry_count: u32;
    static recomp_entries: u8;
    static recomp_module_count: u32;
    static recomp_modules: u8;
}

/// called by overrides/multipliers.c each time a multiplier boosts a gain.
#[no_mangle]
pub extern "C" fn smt4_log_override(
    resource: *const c_char,
    lr: u32,
    total_before: u32,
    delta_in: i32,
    delta_out: i32,
    num: i32,
    den: i32,
) {
    let resource = if resource.is_null() {
        "?"
    } else {
        // SAFETY: all callers pass a string literal
        unsafe { CStr::from_ptr(resource) }.to_str().unwrap_or("?")
    };
    let line = format!(
        "multiplier: {resource} {delta_in} -> {delta_out} (x{num}/{den}), total before {total_before}, from 0x{lr:08X}"
    );
    log::info!("{line}");
    hook_log(&line);
}

/// appends a line to the file named by SMT4_HOOK_LOG, when it is set, without
/// going through the logger, so it works before and regardless of it.
fn hook_log(line: &str) {
    use std::io::Write;
    let Some(path) = std::env::var_os("SMT4_HOOK_LOG") else { return };
    if let Ok(mut f) = std::fs::OpenOptions::new().create(true).append(true).open(path) {
        let _ = writeln!(f, "{line}");
    }
}

fn hook_log_start() {
    hook_log("--- sdds4 started, multiplier hooks linked ---");
}

/// what the program shows over the game: the alignment, and noclip's
/// notices.
#[derive(Default)]
struct Overlay {
    alignment: alignment::Alignment,
    noclip: noclip::Noclip,
}

impl GameOverlay for Overlay {
    fn frame(&mut self, memory: &mut Memory) -> OverlayText {
        let mut text = self.alignment.frame(memory);
        if let Some(notice) = self.noclip.frame() {
            text.notice = Some(notice);
        }
        text
    }
}

/// this build's cheats, written to a portable folder that has none yet
const CHEATS: &str = include_str!("../cheats/00040000000E5C00.txt");

/// portable mode: with a portable.txt beside the program, everything Zakuro
/// keeps (saves, states, settings, cheats, mods, logs) goes in a zakuro
/// folder beside it instead of the user's, and the caches, Zakuro's and the
/// GPU driver's, in zakuro/cache. Zakuro finds its folders from these
/// variables alone, so they're pointed there before it starts. On macOS it
/// finds them from HOME, which is too much to move, so there it does nothing.
fn portable() {
    let Some(dir) = std::env::current_exe().ok().and_then(|exe| exe.parent().map(std::path::Path::to_path_buf)) else {
        return;
    };
    if !dir.join("portable.txt").is_file() {
        return;
    }
    let (kept, cache): (&[&str], &str) = if cfg!(windows) {
        (&["APPDATA"], "LOCALAPPDATA")
    } else if cfg!(target_os = "macos") {
        hook_log("portable: not on macOS, where Zakuro's folders come from HOME");
        return;
    } else {
        (&["XDG_DATA_HOME", "XDG_CONFIG_HOME"], "XDG_CACHE_HOME")
    };
    for var in kept {
        std::env::set_var(var, &dir);
    }
    std::env::set_var(cache, dir.join("zakuro").join("cache"));
    let cheats = dir.join("zakuro").join("cheats").join("00040000000E5C00.txt");
    if !cheats.exists() {
        let _ = std::fs::create_dir_all(cheats.parent().unwrap());
        let _ = std::fs::write(&cheats, CHEATS);
    }
    hook_log(&format!("portable: keeping everything in {}", dir.join("zakuro").display()));
}

fn main() {
    hook_log_start();
    portable();
    // SAFETY: the tables 3dsrecomp wrote beside the code build.rs links in
    let code = unsafe {
        zakuro::Linked::new(
            0x00040000000E5C00,
            recomp_abi,
            addr_of!(recomp_entries) as *const c_void,
            recomp_entry_count,
            addr_of!(recomp_modules) as *const c_void,
            recomp_module_count,
        )
    };
    zakuro::run_with(Some(code), Some(Box::new(Overlay::default())));
}
