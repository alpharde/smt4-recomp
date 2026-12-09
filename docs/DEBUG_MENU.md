# Debug menu

The game still has its developers' menu, the one
[TCRF](https://tcrf.net/Shin_Megami_Tensei_IV/Debug_Menu) reaches with a
doctored save: a list of 20 scenes to jump to, shown as an empty list.
The `[Debug Menu]` cheat (control byte `0x004EFF09`) takes you there, and
this build draws the list again, along with the debug screens behind it
that lost their drawing, EVENT VIEW, the sound test and the effect editor
(whose file list it gives back too):

- turn it on in the field, a dungeon, the world map, a terminal or Mikado,
  and the game leaves for the menu (anywhere else, it waits until you get
  to one of those);
- it goes once; turn it off and on again to go back;
- **Up/Down** pick an item (it wraps), **Left/Right** jump to the first
  and the last, **A** starts it.

Leaving a game for the menu drops what isn't saved. Some items are broken
or leftovers (see below), and the game may need a reset after them.

Code: `overrides/debugmenu.c` (getting there) and `overrides/debugdraw.c`
(drawing), and their patches in `tools/build/src/patch.rs`.

## The menu

The top screen shows a debug background (`title\titleDbgBg.cpp`): the
game's pentagram, "ROMロード 真・女神転生IV" ("ROM load, Shin Megami Tensei
IV") and the build date, **May 1 2013 15:08**. The items, in the game's
order (the names are in the code, at `0x00446F2C`):

| # | Item | Sequence | Tried here, from a game in its prologue |
|---|---|---|---|
| 1 | GAME START | 1 | the title, from its intro |
| 2 | EPL EDITOR | 2 | **drawn again** (below): the effect editor; LOAD(EPL) loads the effects on the ROM |
| 3 | CAMP | 3 | the party screen |
| 4 | EVENT VIEW | 4 | **drawn again** (below); event 000 is Aquila Statue Plaza |
| 5 | BATTLE | 5 | the battle debug menu, which still draws its own text |
| 6 | MAP | 6 | black screen, also from a fresh boot |
| 7 | NAVI | 7 | nothing: the bottom screen's map, which the prologue's street has none of (below) |
| 8 | LMAP | 8 | the world map, L001; stalls loading here (below) |
| 9 | SHOP | 10 | the Black Market |
| 10 | NAME | 11 | name entry |
| 11 | BIBLE | 12 | the game stops: it needs a mode the scripts set; given one, the Compendium screens (below) |
| 12 | TERMINAL | 13 | |
| 13 | MIKADO | 14 | "Where will you go?" over Mikado's districts |
| 14 | SOUND TEST | 15 | **drawn again** (below) |
| 15 | QUEST CENTER | 16 | black: its debug start hides it, and switches five story flags on (below) |
| 16 | NPC ROOM | 17 | |
| 17 | STAFFROLL | 19 | |
| 18 | ONE'S ROOM | 20 | |
| 19 | CLEAR SAVE | 21 | |
| 20 | ADD ON CONTENTS | 23 | |

TCRF lists them in another order; the table is the code's. TCRF, with a
real save loaded, has MAP put you in Shinjuku's Government Office Plaza and
LMAP show the world map; here both stall (see NAVI and LMAP below).

### NAVI and LMAP

**NAVI** (sequence 7, `mapnavi\naviMain.cpp`) is the bottom screen's map
of the area you're in, the one the field and the world map make for
themselves (`f_00291CAC`), started on its own: tasks "NAVI PROC" and "NAVI
DOWN" run it and draw it, "NAVI FADE DRAW" fades it, its state at
`[0x0044CDF0]`. Both only run when `f_002879C0` allows (every map but the
world maps 0x65 to 0x67 before they're unlocked) and draw the current
map's navigation. The prologue's Tokyo street, the only place this
project's test games reach, has no bottom-screen map in the field either,
so NAVI shows nothing there; it wasn't tried anywhere with one.

**LMAP** (sequence 8, `map\lmapMain.cpp`, state at `[0x00447060]`) is the
world map. Its start sets world map 0x65 (`map/L001`, on the ROM with L002
and L003), entry 1, whatever the save; its calc (`f_001D3D40`) loads it in
phases. From the debug menu here it gets to phase 5, which waits for the
field's loader (`f_0027D334` → `f_001E3408`, state at `[[0x00447E58]]`) to
place the map's NPCs (`character/npc/npc_%02d.bam`). The first one,
`npc_19.bam`, reads fine; once its textures go to VRAM (eight DMAs in one
batch), the GPU's queue goes quiet and the game's next wait for the GPU
runs out its time (nngx's timeout, which `f_0010E7CC` is set up to report,
`f_00113104`). It goes on that way, an NPC about every ten seconds, the
top screen still and the bottom one black. MAP stalls the same way.

The `0xFFFF8001` in Zakuro's log is that report: it reads the GPU's
registers with GSP's ReadHWRegs (`f_00147BB8`, header `0x00040080`), whose
answer goes to the receive buffer the caller sets at TLS + 0x180 (here
+ 0x184 the address); Zakuro writes it through word 4 of the command
buffer, a leftover, instead. That's a Zakuro bug, but only the report hits
it. Whether the stall itself is Zakuro's or the save's (TCRF's had been
further in) isn't settled.

## How the game gets there

The game is a list of 25 **sequences** (scenes), each a start, an end and
an update function, in a table at `0x00446E00`. `f_00104E68` hands it to
the sequence manager (`f_00109624`), whose state is at `0x004E3F4C`: + 8
the current sequence, + 0xC the next one (-1 for none). It also hands the
menu its items (`f_0010A13C`, 20 of them).

`f_002C59B8(id, arg, size)` changes sequence: it sets the next one and
calls the current one's end. The manager's update, `f_001181F4`, starts
the next one once the current one's update says it's done. When one ends
with none next, it starts **sequence 0**: the menu is the game's fallback.

Sequence 0 starts a task named "StartMenu", `f_00210640`, whose state is
at `0x004E3F64`: + 4 the items (a name and a sequence, 8 bytes each), + 8
how many, + 0xC the one picked. Each frame it reads the game's actions
(the table at `0x004099C0`): A starts the picked item's sequence, Up/Down
move by one, Right/Left by 25, kept within the list. Nothing draws it: the
task has no drawing, and none of the game's text calls are left in it.

## What the cheat does

`smt4_debug_menu`, called by the patch at the entry of the pad update,
`f_001078D8`, once a frame:

- when the cheat goes on, it asks to go;
- when the current sequence is the field (6), the world map (8), a
  terminal (13) or Mikado (14), with none next and for at least 60 frames,
  it turns that call into a call to `f_002C59B8(0, 0, 0)`: at a function's
  entry the context holds every register, so it sets r0 to r2 and r15 and
  leaves with `EXIT_UNWIND`, and Zakuro carries on from r15. The change
  returns to the pad update's caller; the pad isn't read for that frame.

The list of sequences is short on purpose. Leaving one that's still loading
or running a thread of its own frees what it's using: tried right after
booting and at the title's intro, the game read address 0 and crashed. The
game itself leaves these four from anywhere in them.

## Drawn again

The shipped game kept these screens' logic and their state but not their
drawing. The debug menu's, EVENT VIEW's and the sound test's debug prints
were compiled out, call and all (no empty print function is left with
strings passed to it), and their draw tasks are empty functions. What's
drawn here is what their state holds, as their code reads and changes it,
in the style of the debug menus that still draw: the battle debug menu's,
`AsdListBox` (`f_001FE590`), style 0 (`0x00409B60`). TCRF's screenshot of
that one shows the same blue title bar and green row. The effect editor
lost less: its lines are still written out, and only printing them is
gone (below).

**Debug menu**: the 20 items, 16 rows at a time, scrolling with the cursor,
under "Start Menu".

**EVENT VIEW** (state at `[0x0043E0D0]`, its calc `f_001E4C7C`):

| Row | Shows | What the code does with it |
|---|---|---|
| Event | `+ 0x14`, 0 to 999, as `eNNN.bf` | A loads `event/eNNN/eNNN.bf` and `.mbm` and runs it; Left/Right by 1, L/R by 10 |
| Procedure | `+ 0x18` | the procedure of that script A runs (`f_002971E4`) |
| Flags... | | A opens the flag editor (below) |
| Load from PC | `+ 0x20` | while the event runs, the loader (`f_002AE6C8`) leaves "rom:/" off file names (`0x00465040`): the developers' PC |
| Start black | `+ 0x23` | both screens held faded out before it starts (`f_00282E6C(screen, 255)`) |
| Set its flag | `+ 0x24` | the event's flag set when it ends (`f_002899C4`) |

Start leaves. The **flag editor** (`f_002D85A4`, cursor at `0x0043E360`)
covers the game's 2048 flags, bits from `[0x0043E2A8 + 4] + 0xB9A4`: a page
of 256 as 16 rows of 16, the cursor's flag highlighted and said in full at
the bottom; Left/Right move by 1, Up/Down by 16, L/R by a page, A switches
the flag, B goes back. The code still reads all 256 flags of the page each
frame and does nothing with them: what was left of its grid.

The labels are this project's, worded from what each row does; the
originals are gone with the drawing.

**SOUND TEST** (state at `[0x0044E110]`, its calc `f_001E9518`): ten tests,
Left/Right to pick, A to run, Start to leave. Each is one call into the
sound code; the screen shows which, with its arguments as in the code
(`f_002A0640(0x1000004, 0, 60)` and so on), on the bottom screen where its
draw task ("ST D") was. What each call does isn't worked out yet.

**EPL EDITOR**, the effect editor (AsdSDK's `EffectEditor`), on the bottom
screen. It's built on the SDK's menus (effMenu): boxes of rows, each a
label and a value the row edits, from tables in the data (`{label, type,
value, min, max, step}`, the menus around `0x0044F5E8`, their rows around
`0x004637C0`). The menus still draw their boxes; each row is still
formatted for printing (`sprintf` into a buffer, "%-7s:%-d", "%-7s:%-4.1f",
"%-7s:ADD" and so on), and only the print, its call taken out, is gone, at
eight places in the menu's draw (`f_001B1A88`) and two in the file
chooser's (`f_002F8270`): with r0 x, r1 y, r2 a colour and r3 the line.
This build keeps each line there, and draws them on the boxes.

The colours are effMenu's numbers, the palette with the print: 5 a title
(blue here), 4 the cursor's row (green), 2, 4, 5 and 6 the red, green, blue
and alpha labels of a colour, and 8 more for a row that can't be changed
(dimmed). Rows are 10 high, so the debug font is at 3/4 its size.

What it does, from its first menu, PARTS LIST v40:

| Row | What happens |
|---|---|
| NEW PARTS | a list of the kinds of parts (PARTICLE, POLY RING, FILTER...), and theirs; a new part loads a sample, `effect_editor/sample/*.EP`, which isn't on the ROM: the game stops with a fatal error |
| LOAD PARTS | a part from `effect_editor/ep/`, which isn't on the ROM either: nothing happens |
| LOAD(EPL) | the file chooser, then the effect: its parts in the list, and the effect playing on the top screen |
| EXIT | "EXIT OK?", NO and YES; YES goes back to the debug menu |

With an effect loaded, the list has its parts (R-NOMAL 17, P-SPARK 6, the
frame each starts on, which Left/Right change) and SAVE(EPL), NEW,
POSETURE, and each part's menus: EDIT (LIFE, SPEED, TYPE, COLOR and so
on), with the colour editor's gradient and POINT, FRAME, ALPHA, BLEND, FADE
IN and FADE OUT under it, and POSETURE (SCALE, POSITION, SIZE, OFFSET...).
SAVE(EPL) and SAVE(EP) weren't tried.

**The file chooser.** LOAD(EPL) asks `f_00243234("effect_editor/", ...)`
for a file each frame until it has one. Its list of the folder's files
(`0x0044EA80 + 0x3C`) came from the developers' PC: the call that made it
is gone, a `nop` at `0x002432C4` with the list left 0, so the shipped game
made its chooser again each frame from nothing, and the editor waited on
it for good, B and all. This build makes the list the chooser reads: blocks
of the game's heap (`f_002C34A4`, which the game frees when it's done), the
folder at + 4 and the files from + 8, each with its kind at + 0 (0, a
plain file), its name at + 0xC and the previous and next files at + 0x3C
and + 0x40. The files are the 47 effects in `effect_editor/` on the ROM,
named in `overrides/debugdraw.c` (nothing here lists a folder); the battles
load some of them too. Up/Down move, L/R move by 18, A loads, B goes back.
LOAD PARTS' folder, `effect_editor/ep/`, isn't there: it's answered as if
B had been pressed.

### How

`overrides/debugdraw.c` calls the game's own debug drawing:
`f_002C3BA8([0x0044EA00])` binds the screen a draw task is drawing,
`f_002C1D3C([0x0044EA00], 0)` resets the 2D state, `f_002B7A10` fills a
rectangle (r0 to r3 the corners' colours, float RGBA; s0 to s3 x, y, width,
height) and `f_002AEFC8` writes a line in the debug font (r0 a colour, r1
the text, s0 and s1 x and y). Rectangles are queued before any text: one
queued after a line ends up under the box.

The calls are made from the entry of a function the screen runs each
frame, where the context holds every register, one call at a time: the
hook saves the registers, sets a call up with r14 pointing back at that
entry and leaves with `EXIT_UNWIND`; Zakuro carries on from r15, and when
the call returns to the entry, the hook sets up the next. After the last,
the registers go back and the function runs as it was called. No C stack
is held across a call, so one that stops for its budget or an svc just
carries on later. Strings go 64 bytes below the stack pointer, one at a
time.

The hook comes before the entry block's budget check. When a run hasn't
the budget for a whole block, Zakuro runs that block's instructions in its
interpreter instead, and a call returning to the entry then would have run
the function's own instructions in the middle of the drawing. That only
happens when other threads are ready to run: the effect editor's chooser,
with the field still at work behind it, crashed some 20 seconds after a
press of the D-pad. A function that goes on once it's drawn can also be
stopped for its budget right after and entered again; the drawing is done
for that call, so its entry goes on, until a second hook, past the budget
check, says the function went on.

- The debug menu draws from its task, `f_00210640` (it has no draw task).
- EVENT VIEW draws from its upper draw task, `f_0020F55C`, a bare "return
  0" the whole game shares: only when the task calling it is a child of
  EVENT VIEW's calc task (the task lists at `[0x004E3CF4]`: a task's
  handle low 20 bits at `+ 0x24`, its parent at `+ 0x54`). Drawn from the
  calc, nothing showed: a draw task binds the screen first.
- The sound test draws from its draw task, `f_002CA6A4`, `push`, a nop
  where its call was, `return 0`, the same way.
- The effect editor draws from its bottom screen's draw task,
  `f_002FCC94`, in its place: it makes the task's two calls (bind the
  screen, draw the boxes, `f_002D7D1C`), then the lines, kept from the
  last frame's prints (`f_00302458`, which empties the boxes' lists at the
  start of each frame, empties them too), and returns 0 as the task would.
  The chooser's list is made at the entry of `f_00243234` and handed over
  where the PC's was.

### BIBLE and QUEST CENTER

Neither is a debug screen: both are the game's own, which the debug menu
starts without what the game gives them.

**BIBLE** (sequence 12, `bible\bibleMain.cpp`, state at `[0x0043DA10]`)
is the Compendium and its kin. Its task, "BibleMainProc" (`f_001E4640`),
makes one of five screens by a mode at `0x0043DA14` and runs it ("BibleDrawUp"
and "BibleDrawDown" are empty, each screen draws itself):

| Mode | Screen | Code |
|---|---|---|
| 0 | Compendium: Lv, Race, Name, Summon Cost; Profile, Skill, Sort, Summon | `bibleDevil.cpp` (`f_003A8A44`, 0) |
| 1 | Register: the same list; Profile, Skill, OLD, R.All, OK | `bibleDevil.cpp` (`f_003A8A44`, 1) |
| 2 | Analyze: Lv, Race, Name, HP, MP | `bibleAnalyze.cpp` (`f_003AAA40`) |
| 3 | Horde Compendium: Name, Obtain Cost (the cut Legion skills, with English text) | `bibleLegionSkill.cpp` (`f_003AC484`) |
| 4 | "Shinjuku's demon information", the area's encounter list: Lv, Race, Name, Macca; Last Map, Next Map | `bibleAnalyze.cpp` (`f_003AA9F4`) |

The game sets the mode, 0 to 3, before starting it from a command
(`f_001D0650`, at `0x001D1008`, `0x001D10C0`, `0x001D0C30` and
`0x001D0DD8`); nothing found sets 4. From the debug menu the mode is still
-1, its value at boot, so the task calls through no screen at all
(`0x001E4744`) and the game's main thread stops. Given each mode (the
mode written by hand, then BIBLE picked), each screen comes up and B goes
back to the debug menu; their lists were empty in this project's test
games, the prologue, and the encounter list's map didn't change with the
D-pad.

**QUEST CENTER** (sequence 16, `quest_center\qcMain.cpp`, state at
`[0x0044DB8C]`) is the hunters' quest desk: started with no arguments, as
the debug menu does, it opens desk 1, K's Tavern in Mikado. That start
(`f_001A969C`) does two things the game's own doesn't:

- it **switches story flags 0x50, 0x20, 0x5F, 0x143 and 0x157 on**
  (`f_002899C4`, as EVENT VIEW's "set its flag"), what they mean not
  worked out: a game saved after it keeps them;
- it passes 1 as the desk's last argument (`0x0044DB98`), where the game
  passes 0. The desk (`f_00384304`, `f_00384AC8`) then neither draws nor
  updates its screen: a black screen. Its task also skips the change back
  to Mikado or the field when it's done (`0x001A9CB4`), which would leave
  the debug menu to follow; not tried, as nothing shows to finish.

With that word put back to 0 after the start (by hand), the desk comes up
as in the game: K greets you ("Ah, welcome, prentice."), with Look at
blackboard, Talk and Deliver, and the blackboard has the Relic Excavators'
rankings. 2 there, the value that loads the room's model, stayed black.

## Other leftovers

Found while looking for this and the noclip, not all of them reachable:

- the **battle debug menu**, `battle\btlDebug.cpp`, a phase of the
  battle's state machine (`f_001FC644`, phases 1 and 0x17) that TCRF
  reaches after a fight from BATTLE: Flag, Camera, Unit, Param, Bad,
  Stage, Talk, Panel, TalkCtrl, Result, with their names (the menus at
  `0x003C3C24` to `0x003C7944`, the items at `0x004343A8` to
  `0x00435BE8`), and an ENEMY EDIT and a CAMERA EDIT next to them;
- its **TalkCtrl** settings, which [Easy Recruit](RECRUIT.md) answers;
- the developers' **noclip**, which [Noclip](NOCLIP.md) keeps on;
- `npc_room\NpcRoomDebug.cpp` (the NPC ROOM item) and a developer's test,
  `test\motouchiTest.cpp`.
