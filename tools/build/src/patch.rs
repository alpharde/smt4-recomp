//! Patches 3dsrecomp's generated C at sites that aren't function entries, so a
//! RECOMP_OVERRIDE can't reach them. Step 5 of the build runs this after
//! every `3dsrecomp port`; on its own, from the project root:
//!
//!     cargo build-game --patch-only
//!
//! Each patch is anchored on the instruction comment 3dsrecomp writes before
//! the code for each ARM instruction ("/* ADDRESS OPCODE */"), so it fails
//! loudly instead of patching the wrong place if a new port moves things
//! around. Re-running is a no-op.
//!
//! Then the patched files are recompiled with the flags 3dsrecomp uses and put
//! into code/librecomp.a, so `cargo build` picks them up. CC and AR pick the
//! compiler and archiver (default gcc and ar, MinGW-w64's on Windows).

use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use crate::{fail, run, sorted_files};

/// the flags 3dsrecomp compiles generated code with (src/compile.rs)
const CFLAGS: [&str; 4] = ["-O2", "-ffp-contract=off", "-fno-math-errno", "-w"];

const DECLS: [&str; 17] = [
    "extern uint32_t smt4_boost_exp(Context *ctx, uint32_t gain);\n",
    "extern uint32_t smt4_boost_demon_exp(Context *ctx, uint32_t address);\n",
    "extern uint32_t smt4_widen_aspect(Context *ctx, uint32_t bits);\n",
    "extern uint32_t smt4_talk_debug(Context *ctx, uint32_t index, uint32_t value);\n",
    "extern void smt4_noclip_frame(Context *ctx);\n",
    "extern void smt4_noclip_walk(Context *ctx);\n",
    "extern int smt4_debug_menu(Context *ctx);\n",
    "extern int smt4_debug_menu_leave(Context *ctx);\n",
    "extern int smt4_draw_start_menu(Context *ctx);\n",
    "extern int smt4_draw_event_view(Context *ctx);\n",
    "extern int smt4_draw_sound_test(Context *ctx);\n",
    "extern void smt4_epl_print(Context *ctx, uint32_t x, uint32_t y, uint32_t colour, uint32_t text);\n",
    "extern void smt4_epl_clear(Context *ctx);\n",
    "extern int smt4_draw_epl_editor(Context *ctx);\n",
    "extern int smt4_epl_files(Context *ctx);\n",
    "extern uint32_t smt4_epl_file_list(Context *ctx, uint32_t editor);\n",
    "extern void smt4_debug_draw_ran(Context *ctx, uint32_t entry);\n",
];

pub struct Patch {
    pub desc: &'static str,
    /// the instruction comment it's anchored on
    pub anchor: &'static str,
    /// the text right after it
    pub old: &'static str,
    pub new: &'static str,
}

pub const PATCHES: [Patch; 35] = [
    Patch {
        desc: "hero EXP from battle results: hero.exp(r1) + gain(r0) at 0x0018CF84",
        anchor: "/* 0018CF84 E0817000 */",
        old: "    uint32_t m = reg0_;",
        new: "    uint32_t m = smt4_boost_exp(ctx, reg0_); /* smt4-recomp: EXP multiplier */",
    },
    // the gain is boosted where it's loaded, and written back, because
    // 0x0018D230 later re-reads it through a pointer to undo the add
    Patch {
        desc: "demon EXP from battle results: load of results[0x35B8 + id*4] at 0x0018D190",
        anchor: "/* 0018D190 E5900000 */",
        old: "    uint32_t v = mem_read32(ctx, oa);",
        new: "    uint32_t v = smt4_boost_demon_exp(ctx, oa); /* smt4-recomp: EXP multiplier */",
    },
    Patch {
        desc: "widescreen: aspect (s1) on entry to the perspective builder at 0x002B761C",
        anchor: "/* 002B761C E92D4010 */",
        old: "    { uint32_t base = reg13_, p = base - 8, fin = base - 8;",
        new: "    vfp1_ = smt4_widen_aspect(ctx, vfp1_); /* smt4-recomp: widescreen */\n    { uint32_t base = reg13_, p = base - 8, fin = base - 8;",
    },
    Patch {
        desc: "widescreen: aspect (s3) on entry to the camera's SetPerspective at 0x002C1FFC",
        anchor: "/* 002C1FFC E92D4070 */",
        old: "    { uint32_t base = reg13_, p = base - 16, fin = base - 16;",
        new: "    vfp3_ = smt4_widen_aspect(ctx, vfp3_); /* smt4-recomp: widescreen */\n    { uint32_t base = reg13_, p = base - 16, fin = base - 16;",
    },
    // r4 is the talk context, oa = r4 + 0x22A8 + index * 4
    Patch {
        desc: "easy recruit: talk debug setting read by script native 0x0259 at 0x002F1298",
        anchor: "/* 002F1298 E59002A8 */",
        old: "    uint32_t v = mem_read32(ctx, oa);",
        new: "    uint32_t v = smt4_talk_debug(ctx, (oa - reg4_ - 0x22A8u) >> 2, mem_read32(ctx, oa)); /* smt4-recomp: easy recruit */",
    },
    // right after the bl to nn::hid::PadReader::Read at 0x001078E8, once a
    // frame, menus and battles too
    Patch {
        desc: "noclip: the developers' noclip byte kept with the cheat, after the pad is read at 0x001078EC",
        anchor: "/* 001078EC E3500000 */",
        old: "    {\n    uint32_t b = 0x00000000u;",
        new: "    smt4_noclip_frame(ctx); /* smt4-recomp: noclip */\n    {\n    uint32_t b = 0x00000000u;",
    },
    // the player's two update functions, past their early returns for
    // events and menus, before their wall collision and gravity
    Patch {
        desc: "noclip: flying up and down in the player's update at 0x001FA958",
        anchor: "/* 001FA958 E5991368 */",
        old: "    { uint32_t base = reg9_, oa = base + 0x368u;",
        new: "    smt4_noclip_walk(ctx); /* smt4-recomp: noclip */\n    { uint32_t base = reg9_, oa = base + 0x368u;",
    },
    Patch {
        desc: "noclip: flying up and down in the player's other update at 0x002FBA54",
        anchor: "/* 002FBA54 E5990368 */",
        old: "    { uint32_t base = reg9_, oa = base + 0x368u;",
        new: "    smt4_noclip_walk(ctx); /* smt4-recomp: noclip */\n    { uint32_t base = reg9_, oa = base + 0x368u;",
    },
    // the pad update's entry, where the context holds every register: when
    // the cheat asks, the call becomes one to ChangeSequence(0) at
    // 0x002C59B8, which Zakuro carries on with from r15
    Patch {
        desc: "debug menu: ChangeSequence(0) in place of the pad update at 0x001078D8",
        anchor: "/* 001078D8 E92D41F0 */",
        old: "    { uint32_t base = reg13_, p = base - 24, fin = base - 24;",
        new: "    if (smt4_debug_menu(ctx)) { ctx->budget = budget_; return; } /* smt4-recomp: debug menu */\n    { uint32_t base = reg13_, p = base - 24, fin = base - 24;",
    },
    // ChangeSequence's own entry (a copy of it is also inlined in
    // f_002FAF4C, which this anchor leaves alone): when the field, the world
    // map or a terminal the cheat sent on its way out changes sequence, the
    // change is to sequence 0, the menu; and QUEST CENTER started from the
    // menu gets its arguments. Before the budget check, as the drawing hooks
    // below, so it runs whatever the budget; r0 to r2 are in the locals
    // there, and the hook leaves them in the context to take up
    Patch {
        desc: "debug menu: ways out going to the menu, and QUEST CENTER's arguments, at ChangeSequence's entry 0x002C59B8",
        anchor: "void f_002C59B8(Context *ctx) {\n",
        old: "    BLOCK_TO(0x002C59B8u, 22, out_of_budget_0);",
        new: "    if (smt4_debug_menu_leave(ctx)) { reg0_ = ctx->r[0]; reg1_ = ctx->r[1]; reg2_ = ctx->r[2]; } /* smt4-recomp: debug menu */\n    BLOCK_TO(0x002C59B8u, 22, out_of_budget_0);",
    },
    // the debug screens' per-frame functions' entries, also with every
    // register in the context: what they no longer draw is drawn from
    // there, one call to the game's own drawing at a time, each returning
    // to the entry (overrides/debugdraw.c)
    Patch {
        desc: "debug menu: its list drawn at the entry of StartMenu's task at 0x00210640, before its budget check",
        anchor: "L_00210640:\n",
        old: "    BLOCK_TO(0x00210640u, 6, out_of_budget_0);",
        new: "    switch (smt4_draw_start_menu(ctx)) { case 1: ctx->budget = budget_; return; case 2: SYNC_IN(); break; default: break; } /* smt4-recomp: debug draw */\n    BLOCK_TO(0x00210640u, 6, out_of_budget_0);",
    },
    Patch {
        desc: "debug menu: StartMenu's task going on past its budget check at 0x00210640",
        anchor: "/* 00210640 E92D4010 */",
        old: "    { uint32_t base = reg13_, p = base - 8, fin = base - 8;",
        new: "    smt4_debug_draw_ran(ctx, 0x00210640u); /* smt4-recomp: debug draw */\n    { uint32_t base = reg13_, p = base - 8, fin = base - 8;",
    },
    // EVENT VIEW's upper draw task is this shared "return 0"; the hook
    // draws only when it's called for EVENT VIEW
    Patch {
        desc: "debug menu: EVENT VIEW drawn at the entry of its draw task, the shared return 0 at 0x0020F55C, before its budget check",
        anchor: "L_0020F55C:\n",
        old: "    BLOCK_TO(0x0020F55Cu, 2, out_of_budget_0);",
        new: "    switch (smt4_draw_event_view(ctx)) { case 1: ctx->budget = budget_; return; case 2: SYNC_IN(); break; default: break; } /* smt4-recomp: debug draw */\n    BLOCK_TO(0x0020F55Cu, 2, out_of_budget_0);",
    },
    Patch {
        desc: "debug menu: the shared return 0 going on past its budget check at 0x0020F55C",
        anchor: "/* 0020F55C E3A00000 */",
        old: "    {\n    uint32_t b = 0x00000000u;",
        new: "    smt4_debug_draw_ran(ctx, 0x0020F55Cu); /* smt4-recomp: debug draw */\n    {\n    uint32_t b = 0x00000000u;",
    },
    Patch {
        desc: "debug menu: the sound test drawn at the entry of its emptied draw task at 0x002CA6A4, before its budget check",
        anchor: "L_002CA6A4:\n",
        old: "    BLOCK_TO(0x002CA6A4u, 4, out_of_budget_0);",
        new: "    switch (smt4_draw_sound_test(ctx)) { case 1: ctx->budget = budget_; return; case 2: SYNC_IN(); break; default: break; } /* smt4-recomp: debug draw */\n    BLOCK_TO(0x002CA6A4u, 4, out_of_budget_0);",
    },
    Patch {
        desc: "debug menu: the sound test's draw task going on past its budget check at 0x002CA6A4",
        anchor: "/* 002CA6A4 E92D4010 */",
        old: "    { uint32_t base = reg13_, p = base - 8, fin = base - 8;",
        new: "    smt4_debug_draw_ran(ctx, 0x002CA6A4u); /* smt4-recomp: debug draw */\n    { uint32_t base = reg13_, p = base - 8, fin = base - 8;",
    },
    Patch {
        desc: "EPL editor: effMenu's print of a menu's title, taken out (mov r0, r0) at 0x001B1B30",
        anchor: "/* 001B1B30 E1A00000 */",
        old: "    uint32_t m = reg0_;",
        new: "    smt4_epl_print(ctx, reg0_, reg1_, reg2_, reg3_); /* smt4-recomp: EPL editor */\n    uint32_t m = reg0_;",
    },
    Patch {
        desc: "EPL editor: effMenu's print of an RGBA value's red, taken out (mov r0, r0) at 0x001B1ED0",
        anchor: "/* 001B1ED0 E1A00000 */",
        old: "    uint32_t m = reg0_;",
        new: "    smt4_epl_print(ctx, reg0_, reg1_, reg2_, reg3_); /* smt4-recomp: EPL editor */\n    uint32_t m = reg0_;",
    },
    Patch {
        desc: "EPL editor: effMenu's print of an RGBA value's green, taken out (mov r0, r0) at 0x001B1F28",
        anchor: "/* 001B1F28 E1A00000 */",
        old: "    uint32_t m = reg0_;",
        new: "    smt4_epl_print(ctx, reg0_, reg1_, reg2_, reg3_); /* smt4-recomp: EPL editor */\n    uint32_t m = reg0_;",
    },
    Patch {
        desc: "EPL editor: effMenu's print of an RGBA value's blue, taken out (mov r0, r0) at 0x001B1F84",
        anchor: "/* 001B1F84 E1A00000 */",
        old: "    uint32_t m = reg0_;",
        new: "    smt4_epl_print(ctx, reg0_, reg1_, reg2_, reg3_); /* smt4-recomp: EPL editor */\n    uint32_t m = reg0_;",
    },
    Patch {
        desc: "EPL editor: effMenu's print of an RGBA value's alpha, taken out (mov r0, r0) at 0x001B1FE0",
        anchor: "/* 001B1FE0 E1A00000 */",
        old: "    uint32_t m = reg0_;",
        new: "    smt4_epl_print(ctx, reg0_, reg1_, reg2_, reg3_); /* smt4-recomp: EPL editor */\n    uint32_t m = reg0_;",
    },
    Patch {
        desc: "EPL editor: effMenu's print of a row, taken out (mov r0, r0) at 0x001B21E8",
        anchor: "/* 001B21E8 E1A00000 */",
        old: "    uint32_t m = reg0_;",
        new: "    smt4_epl_print(ctx, reg0_, reg1_, reg2_, reg3_); /* smt4-recomp: EPL editor */\n    uint32_t m = reg0_;",
    },
    Patch {
        desc: "EPL editor: effMenu's print of a row with no value, taken out (mov r0, r0) at 0x001B2434",
        anchor: "/* 001B2434 E1A00000 */",
        old: "    uint32_t m = reg0_;",
        new: "    smt4_epl_print(ctx, reg0_, reg1_, reg2_, reg3_); /* smt4-recomp: EPL editor */\n    uint32_t m = reg0_;",
    },
    Patch {
        desc: "EPL editor: effMenu's print of a row of a list, taken out (mov r0, r0) at 0x001B272C",
        anchor: "/* 001B272C E1A00000 */",
        old: "    uint32_t m = reg0_;",
        new: "    smt4_epl_print(ctx, reg0_, reg1_, reg2_, reg3_); /* smt4-recomp: EPL editor */\n    uint32_t m = reg0_;",
    },
    Patch {
        desc: "EPL editor: the printed lines forgotten with effMenu's command lists at 0x00302458",
        anchor: "/* 00302458 E59F1030 */",
        old: "    { uint32_t base = 0x00302460u, oa = base + 0x30u;",
        new: "    smt4_epl_clear(ctx); /* smt4-recomp: EPL editor */\n    { uint32_t base = 0x00302460u, oa = base + 0x30u;",
    },
    Patch {
        desc: "EPL editor: the bottom screen's draw task drawn with the printed lines at 0x002FCC94, before its budget check",
        anchor: "L_002FCC94:\n",
        old: "    BLOCK_TO(0x002FCC94u, 4, out_of_budget_0);",
        new: "    switch (smt4_draw_epl_editor(ctx)) { case 1: ctx->budget = budget_; return; case 2: SYNC_IN(); break; default: break; } /* smt4-recomp: debug draw */\n    BLOCK_TO(0x002FCC94u, 4, out_of_budget_0);",
    },
    Patch {
        desc: "EPL editor: effMenu's print of the file chooser's folder, taken out (mov r0, r0) at 0x002F865C",
        anchor: "/* 002F865C E1A00000 */",
        old: "    uint32_t m = reg0_;",
        new: "    smt4_epl_print(ctx, reg0_, reg1_, reg2_, reg3_); /* smt4-recomp: EPL editor */\n    uint32_t m = reg0_;",
    },
    Patch {
        desc: "EPL editor: effMenu's print of the file chooser's files, taken out (mov r0, r0) at 0x002F8690",
        anchor: "/* 002F8690 E1A00000 */",
        old: "    uint32_t m = reg0_;",
        new: "    smt4_epl_print(ctx, reg0_, reg1_, reg2_, reg3_); /* smt4-recomp: EPL editor */\n    uint32_t m = reg0_;",
    },
    Patch {
        desc: "EPL editor: the save dialog's keyboard, effMenu's print of the name typed so far, taken out (mov r0, r0) at 0x002F2D30",
        anchor: "/* 002F2D30 E1A00000 */",
        old: "    uint32_t m = reg0_;",
        new: "    smt4_epl_print(ctx, reg0_, reg1_, reg2_, reg3_); /* smt4-recomp: EPL editor */\n    uint32_t m = reg0_;",
    },
    Patch {
        desc: "EPL editor: the save dialog's keyboard, effMenu's print of each key, taken out (mov r0, r0) at 0x002F2DA0",
        anchor: "/* 002F2DA0 E1A00000 */",
        old: "    uint32_t m = reg0_;",
        new: "    smt4_epl_print(ctx, reg0_, reg1_, reg2_, reg3_); /* smt4-recomp: EPL editor */\n    uint32_t m = reg0_;",
    },
    Patch {
        desc: "EPL editor: the save dialog's keyboard, effMenu's print of the BS key, taken out (mov r0, r0) at 0x002F2DF4",
        anchor: "/* 002F2DF4 E1A00000 */",
        old: "    uint32_t m = reg0_;",
        new: "    smt4_epl_print(ctx, reg0_, reg1_, reg2_, reg3_); /* smt4-recomp: EPL editor */\n    uint32_t m = reg0_;",
    },
    Patch {
        desc: "EPL editor: the save dialog's keyboard, effMenu's print of the OK key, taken out (mov r0, r0) at 0x002F2E14",
        anchor: "/* 002F2E14 E1A00000 */",
        old: "    uint32_t m = reg0_;",
        new: "    smt4_epl_print(ctx, reg0_, reg1_, reg2_, reg3_); /* smt4-recomp: EPL editor */\n    uint32_t m = reg0_;",
    },
    Patch {
        desc: "EPL editor: a list of the effects made at the entry of the file chooser's f_00243234, before its budget check",
        anchor: "L_00243234:\n",
        old: "    BLOCK_TO(0x00243234u, 10, out_of_budget_0);",
        new: "    switch (smt4_epl_files(ctx)) { case 1: ctx->budget = budget_; return; case 2: SYNC_IN(); break; default: break; } /* smt4-recomp: EPL editor */\n    BLOCK_TO(0x00243234u, 10, out_of_budget_0);",
    },
    Patch {
        desc: "EPL editor: the file chooser going on past its budget check at 0x00243234",
        anchor: "/* 00243234 E92D4070 */",
        old: "    { uint32_t base = reg13_, p = base - 16, fin = base - 16;",
        new: "    smt4_debug_draw_ran(ctx, 0x00243234u); /* smt4-recomp: EPL editor */\n    { uint32_t base = reg13_, p = base - 16, fin = base - 16;",
    },
    Patch {
        desc: "EPL editor: that list made into the chooser, where the PC's list was (a nop at 0x002432C4) at 0x002432C8",
        anchor: "/* 002432C8 EB032EA2 */",
        old: "    reg14_ = 0x002432CCu; reg15_ = 0x0030ED58u;",
        new: "    reg0_ = smt4_epl_file_list(ctx, reg5_); /* smt4-recomp: EPL editor */\n    reg14_ = 0x002432CCu; reg15_ = 0x0030ED58u;",
    },
];

fn find(haystack: &[u8], needle: &[u8], from: usize) -> Option<usize> {
    haystack.get(from..)?.windows(needle.len()).position(|w| w == needle).map(|i| i + from)
}

fn count(haystack: &[u8], needle: &[u8]) -> usize {
    let mut n = 0;
    let mut at = 0;
    while let Some(i) = find(haystack, needle, at) {
        n += 1;
        at = i + needle.len();
    }
    n
}

/// what patching a file's text did
#[derive(Debug, PartialEq)]
pub enum Outcome {
    Patched,
    Already,
}

/// applies one patch to a file's text, anchor and all already checked to be
/// in it
pub fn apply(text: &mut Vec<u8>, patch: &Patch) -> Result<Outcome, String> {
    let anchor = patch.anchor.as_bytes();
    let at = find(text, anchor, 0).ok_or_else(|| format!("{}: {} is gone", patch.desc, patch.anchor))?;
    // up to the next instruction comment
    let window_end = find(text, b"/*", at + anchor.len())
        .ok_or_else(|| format!("{}: nothing after {}", patch.desc, patch.anchor))?;
    let marker = patch.new.split("/*").next().unwrap_or("").trim().as_bytes();
    // past the next instruction comment too, for an anchor far before it (a
    // function's head): once patched, the comment that ends the window is
    // the patch's own
    let near = &text[at..(at + anchor.len() + 400).max(window_end).min(text.len())];
    if find(near, marker, 0).is_some() {
        return Ok(Outcome::Already);
    }
    let window = &text[at..window_end];
    if count(window, patch.old.as_bytes()) != 1 {
        return Err(format!("{}: expected exactly one {:?} after {}", patch.desc, patch.old, patch.anchor));
    }
    let old_at = at + find(window, patch.old.as_bytes(), 0).unwrap();
    text.splice(old_at..old_at + patch.old.len(), patch.new.bytes());
    let missing: String = DECLS.iter().filter(|d| find(text, d.as_bytes(), 0).is_none()).copied().collect();
    if !missing.is_empty() {
        // before the first generated function
        let first = find(text, b"\nvoid f_", 0).ok_or("no generated function to put the declarations before")? + 1;
        text.splice(first..first, missing.bytes());
    }
    Ok(Outcome::Patched)
}

/// applies every patch; returns the files patched at all
fn patch_all(code: &Path) -> Vec<PathBuf> {
    let sources: Vec<PathBuf> = sorted_files(code, |name| name.starts_with("code") && name.ends_with(".c"));
    // the file each patch goes in, each read once
    let mut hits: Vec<Vec<usize>> = vec![Vec::new(); PATCHES.len()];
    let mut texts: BTreeMap<usize, Vec<u8>> = BTreeMap::new();
    for (index, path) in sources.iter().enumerate() {
        let text = std::fs::read(path).unwrap_or_else(|e| fail(&format!("could not read {}: {e}", path.display())));
        let mut any = false;
        for (patch, files) in PATCHES.iter().zip(&mut hits) {
            if find(&text, patch.anchor.as_bytes(), 0).is_some() {
                files.push(index);
                any = true;
            }
        }
        if any {
            texts.insert(index, text);
        }
    }
    let mut changed = std::collections::BTreeSet::new();
    for (patch, files) in PATCHES.iter().zip(&hits) {
        let [index] = files[..] else {
            fail(&format!("anchor {:?} found in {} files, expected 1", patch.anchor, files.len()))
        };
        let name = sources[index].file_name().unwrap().to_string_lossy().into_owned();
        match apply(texts.get_mut(&index).unwrap(), patch) {
            Ok(Outcome::Already) => println!("already patched: {} ({name})", patch.desc),
            Ok(Outcome::Patched) => {
                println!("patched: {} ({name})", patch.desc);
                changed.insert(index);
            }
            Err(error) => fail(&error),
        }
    }
    for index in &changed {
        let path = &sources[*index];
        std::fs::write(path, &texts[index]).unwrap_or_else(|e| fail(&format!("could not write {}: {e}", path.display())));
    }
    texts.keys().map(|&index| sources[index].clone()).collect()
}

/// recompiles the patched files and the overrides into code/librecomp.a
fn rebuild(root: &Path, code: &Path, files: Vec<PathBuf>, cc: &str, ar: &str) {
    // overrides/*.c are recompiled too, so editing an override's body doesn't
    // need a new port. An override at a *new* address still does: port is
    // what points the callers and the entry table at it.
    let mut sources = files;
    sources.extend(sorted_files(&root.join("overrides"), |name| name.ends_with(".c")));
    let mut objects = Vec::new();
    for path in &sources {
        let obj = code.join(format!("{}.o", path.file_stem().unwrap().to_string_lossy()));
        println!("compiling {}", path.file_name().unwrap().to_string_lossy());
        let mut args: Vec<std::ffi::OsString> = CFLAGS.iter().map(Into::into).collect();
        args.extend(["-I".into(), code.into(), "-c".into(), path.into(), "-o".into(), obj.clone().into()]);
        run(cc, &args, root);
        objects.push(obj);
    }
    // archive members are named after the file, so this replaces the objects
    // 3dsrecomp put there
    let mut args: Vec<std::ffi::OsString> = vec!["r".into(), code.join("librecomp.a").into()];
    args.extend(objects.iter().map(Into::into));
    run(ar, &args, root);
    for obj in &objects {
        let _ = std::fs::remove_file(obj);
    }
    println!("updated librecomp.a with {} object(s)", objects.len());
}

pub fn patch(root: &Path, cc: &str, ar: &str) {
    let code = root.join("code");
    let files = patch_all(&code);
    rebuild(root, &code, files, cc, ar);
}

#[cfg(test)]
mod tests {
    use super::*;

    const GENERATED: &str = "#include \"recomp.h\"\n\nvoid f_0018CF00(Context *ctx) {\n/* 0018CF84 E0817000 */\n    uint32_t m = reg0_;\n    reg7_ = reg1_ + m;\n/* 0018CF88 E5847000 */\n    uint32_t m = reg0_;\n}\n";

    #[test]
    fn patches_once_and_declares() {
        let mut text = GENERATED.as_bytes().to_vec();
        assert_eq!(apply(&mut text, &PATCHES[0]), Ok(Outcome::Patched));
        let s = String::from_utf8(text.clone()).unwrap();
        assert!(s.contains("/* 0018CF84 E0817000 */\n    uint32_t m = smt4_boost_exp(ctx, reg0_); /* smt4-recomp"));
        // only the one after the anchor, not the next instruction's
        assert!(s.contains("/* 0018CF88 E5847000 */\n    uint32_t m = reg0_;"));
        // the declarations go before the first function, once
        let decl = s.find("extern uint32_t smt4_boost_exp").unwrap();
        assert!(decl < s.find("void f_").unwrap());
        assert_eq!(s.matches("extern uint32_t smt4_talk_debug").count(), 1);
        // a second run changes nothing
        assert_eq!(apply(&mut text, &PATCHES[0]), Ok(Outcome::Already));
        assert_eq!(String::from_utf8(text).unwrap(), s);
    }

    #[test]
    fn fails_when_the_code_moved() {
        let mut text = GENERATED.replace("    uint32_t m = reg0_;\n    reg7_", "    uint32_t m = reg2_;\n    reg7_").into_bytes();
        assert!(apply(&mut text, &PATCHES[0]).unwrap_err().contains("expected exactly one"));
    }
}
