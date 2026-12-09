# Noclip

The `[Noclip]` cheat (control byte `0x004EFF08`) lets the hero walk through
walls and fly. While it's on:

| Input | What it does |
|---|---|
| Circle Pad | walks as usual, through walls and buildings |
| D-pad Up (held) | rises, slowly at first and then faster |
| D-pad Down (held) | sinks, through the floor too |

A notice says "Noclip on" and "Noclip off" each time it's switched. Turned
off in the air, the hero falls to the ground below.

While it's on, the game's own field actions are off: the menu, talking,
examining and the look-around camera (B). Turn it off to use them. Area
exits should still work: the player's update still checks them
(`f_0028075C` at `0x001FB038`), though that hasn't been tried in game.

Code: `overrides/noclip.c`, three patches in `tools/build/src/patch.rs`,
and the notices in `src/noclip.rs`.

## The developers' noclip

The game still has the noclip its developers used. One byte, `0x0049FCE8`,
is the field state at `0x0049F91C` + `0x3CC` (the same byte is also reached
as `0x0049FC1C` + `0xCC`). While it's set:

- the player's update skips the wall collision, `f_0027F6FC`, a sphere of
  radius 15 pushed out of the map's collision polygons (loaded from
  `map/mXXX/aXXX_XX.col` by `f_0027B524` into the lists at `0x00446FE8`).
  Floors are polygons too, so the same call keeps the hero on the ground;
- the player's update skips gravity, `y -= 2 + fall speed`;
- the field update (`f_001B94E4`) skips its actions (`0x001B9670`, a
  branch to `0x001BFF04`), the menu, examining and the look-around
  camera, which leaves the D-pad free.

Every other caller of the wall collision checks it too (`0x00271280`,
`0x00276C24`, `0x002C8C90`, the scripted moves). The developers turned it
on and off in the player's update, `0x001FA840`:

```
001FA9A0  ldr    r0, [sb, #0x368]   ; a field mode, 1 only in their build
001FA9A4  cmp    r0, #1
001FA9A8  beq    0x1fa9f0
...
001FA9F0  ldrb   r0, [r5, #0xcc]    ; the noclip byte
...
001FAA00  bl     0x2bffbc           ; action 1 (B) pressed: switch it
001FAA0C  strbne sl, [sb, #0x3cc]
001FAA10  bl     0x2b902c           ; action 5 (D-pad Up) held or repeating
001FAA2C  vstr   s0, [r0, #0x2c]    ; y += 50
001FAA34  bl     0x2b902c           ; action 6 (D-pad Down)
001FAA50  vstr   s0, [r0, #0x2c]    ; y -= 50
```

The actions are a table at `0x004099C0` (pad bit per action) whose counters
`f_001078D8` keeps at `0x004E3C58`. In the shipped game the field mode at
`0x0049F91C + 0x368` is never 1 while walking, so none of this runs.

## What the cheat does

`overrides/noclip.c`, called from three places the patches add:

- `smt4_noclip_frame`, right after the game reads the pad each frame
  (`0x001078EC`, after `nn::hid::PadReader::Read` fills `0x004E3C28`): it
  keeps the noclip byte set while the cheat is on, since the game clears it
  when a map loads, and clear while it's off. When the cheat goes off, it
  gives the hero a small fall speed (player + `0x68`): standing still, the
  game only lets the player fall while it's already falling, and would
  leave them hovering until they walk.
- `smt4_noclip_walk`, in the player's two update functions, where the
  player has control and before their collision and gravity (`0x001FA958`
  in `0x001FA840`, and `0x002FBA54` in the one at `0x002FB7A0`): while D-pad
  Up or Down is held, it moves the player's y, at player + `0x2C` (the
  player's address is at `0x00447E88`). From 4 units an update to 24, a bit
  faster than walking (about 20). These functions only run while the hero
  can be moved, so the D-pad still works in menus and battles.
- `smt4_noclip_on`, which `src/noclip.rs` asks after each frame, to show
  the notices.

The control byte is cleared after reading, as the multipliers' are, so
turning the cheat off turns noclip off.

## Tested

In the opening's burning Tokyo (the first place the hero walks):

- walking into a storefront with it off, the hero slides along the wall;
  with it on, the same input goes straight through;
- flying up and down, the camera following;
- off in the air: the hero falls to the ground;
- the byte set with the cheat off, as a state saved with it on would
  have it: cleared the next frame.

Not tried yet: dungeons, towns with the menu, the world maps (likely the
update at `0x002FB7A0`, which has no gravity), and demons on the map, which
the byte also seems to change (`0x002D2374`).
