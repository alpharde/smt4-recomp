# Overrides

Hand-written C functions that replace generated ones for this title. See
[3dsrecomp's overrides docs](
https://github.com/fearkov/3dsrecomp/blob/main/docs/overrides.md) for the
format. They're compiled in by `3dsrecomp port ... --overrides overrides/`.

- `multipliers.c`: Macca, hero EXP, demon EXP and App Points multipliers driven by the
  cheat menu. See [docs/MULTIPLIERS.md](../docs/MULTIPLIERS.md).
- `recruit.c`: Easy Recruit, the negotiation checks forced the player's
  way. See [docs/RECRUIT.md](../docs/RECRUIT.md).
- `widescreen.c`: the wider projection behind the widescreen cheats. See
  [docs/WIDESCREEN.md](../docs/WIDESCREEN.md).
- `debugmenu.c`: the cheat that takes you to the developers' debug menu.
  See [docs/DEBUG_MENU.md](../docs/DEBUG_MENU.md).
- `debugdraw.c`: draws what the debug menu, EVENT VIEW, the sound test and
  the effect editor lost, by calling the game's own debug drawing from
  their tasks, gives the effect editor's file chooser the list of
  effects its PC used to, and asks BIBLE's mode and QUEST CENTER's desk
  in boxes of their own. Same doc.
- `noclip.c`: the developers' noclip, kept on with the cheat, and flying
  with the D-pad. See [docs/NOCLIP.md](../docs/NOCLIP.md).

Code that isn't at a function entry can't be overridden; those spots are
patched in the generated C by `tools/build/src/patch.rs` instead.
