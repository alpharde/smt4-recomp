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

| # | Item | Sequence | Tried here, from a game in its prologue or in Ueno |
|---|---|---|---|
| 1 | GAME START | 1 | the title, from its intro |
| 2 | EPL EDITOR | 2 | **drawn again** (below): the effect editor; LOAD(EPL) loads the effects on the ROM |
| 3 | CAMP | 3 | the party screen |
| 4 | EVENT VIEW | 4 | **drawn again** (below); event 000 is Aquila Statue Plaza |
| 5 | BATTLE | 5 | the battle debug menu, which still draws its own text |
| 6 | MAP | 6 | the field, at Shinjuku's Government Office Plaza |
| 7 | NAVI | 7 | the bottom screen's map, empty without the field; B goes back (below) |
| 8 | LMAP | 8 | the world map, L001, at the Angel Hazard Zone (below) |
| 9 | SHOP | 10 | the Black Market |
| 10 | NAME | 11 | name entry |
| 11 | BIBLE | 12 | **a box of its modes** (below): the Compendium screens, summoning for 0 Macca |
| 12 | TERMINAL | 13 | the Mikado Terminal, Burroughs, and every terminal in the list, Sky to Purgatorium; Exit goes back |
| 13 | MIKADO | 14 | "Where will you go?" over Mikado's districts |
| 14 | SOUND TEST | 15 | **drawn again** (below) |
| 15 | QUEST CENTER | 16 | **a box of the desks** (below): K's Tavern or a Hunter Association, as in the game |
| 16 | NPC ROOM | 17 | a location to talk to people in: its one debug line, still drawn, "起動する場所ID = 0" ("location ID to start"), Left/Right change it, A starts it (3 is a street in Mikado, "Who will you talk to?"); B goes back |
| 17 | STAFFROLL | 19 | the credits |
| 18 | ONE'S ROOM | 20 | your room in the Barracks, Burroughs asking if you'd like a nap |
| 19 | CLEAR SAVE | 21 | the clear save for New Game Plus ("By saving your clear data...") |
| 20 | ADD ON CONTENTS | 23 | the add-on shop's caution screen; B goes back |

TCRF lists them in another order; the table is the code's. MAP and LMAP
go where TCRF has them since the cheat leaves the map you were on the
game's way; before, they ran out of memory (see NAVI and LMAP below).

### NAVI and LMAP

**NAVI** (sequence 7, `mapnavi\naviMain.cpp`) is the bottom screen's map
of the area you're in, the one the field and the world map make for
themselves (`f_00291CAC`), started on its own: tasks "NAVI PROC" and "NAVI
DOWN" run it and draw it, "NAVI FADE DRAW" fades it, its state at
`[0x0044CDF0]`. Both only run when `f_002879C0` allows (every map but the
world maps 0x65 to 0x67 before they're unlocked). The field passes its own
map (`[0x0049F91C + 0xC]`), the debug menu map 0; and the drawing
(`f_0039F238`) reads the field's state at `0x0049F91C`, which holds a map
only while the field runs. Started from the debug menu, in Ueno's
underground as in the prologue, NAVI shows the map's frame and its moving
background, nothing in it, the top screen left as it was; given the
field's map instead of 0, the same. Showing one would take loading a
map's without the field, which is MAP's job. Nothing in the game leaves
it (B, Start and Select do nothing); in this build B goes back to the
menu, and the cheat leaves it too (its end, `f_001924FC`, frees what it
made).

**LMAP** (sequence 8, `map\lmapMain.cpp`, state at `[0x00447060]`) is the
world map. Its start sets world map 0x65 (`map/L001`, on the ROM with L002
and L003), entry 1, whatever the save; its calc (`f_001D3D40`) loads it in
phases. From the debug menu it comes up and runs, the map as far as the
save has it, from a game in its prologue or one in Ueno.

It ran out of memory at first, as the cheat left the field or the world
map without what they free on their own way out. The game's heap (an
ExpHeap from `0x14000000` to `0x16F00000`, 47 MB, at `[0x00465174] +
0x88`) holds each map while you're on it. The world map frees its own in
the phases it leaves by (its model, `[state + 0xA9C]`, with `f_0026407C`,
then the rest), and only then changes sequence; its end (`f_001D2E0C`)
and update (`f_002B8ADC`) just stop its task and free its state. Changing
sequence straight away, as the cheat did, left the map there:

- left from the **world map**, its model, `map/L001/L001_div.bcmdl`
  (8.5 MB), was still there in the debug menu, and the largest free block
  was 6.7 MB. LMAP loaded the model again; the allocation failed, and
  AsdFile's loader (`f_00113D58`, through `f_002BF798`) wrote the block's
  header and the file from address 0 on, over the game's own data. The
  game's threads then found their handles 0, and it stood still;
- left from the **field**, its map stayed. LMAP's model fit, with some
  640 KB left after it, and the NPCs it loads next (phase 5) waited on the
  GPU for good: the top screen still and the bottom one black;
- **MAP** (the field) started with 2.4 MB left and stayed black the same
  way.

Now the cheat has them leave by their own phases (below), and the debug
menu starts with what the title has, 19 MB free, 15 MB of it in one block.
TCRF's save goes to the debug menu as it's loaded, before any map, which
is why it never ran into this.

The `0xFFFF8001` in Zakuro's log came from that wait: the game reads the
GPU's registers to report the timeout (`f_0010E7CC`, `f_00113104`), with
GSP's ReadHWRegs (`f_00147BB8`, header `0x00040080`), whose answer goes to
the receive buffer the caller sets at TLS + 0x180 (here + 0x184 the
address); Zakuro writes it through word 4 of the command buffer, a
leftover, instead. That's a Zakuro bug, but only the report hits it.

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
  it goes;
- from Mikado and NAVI, it turns that call into a call to `f_002C59B8(0, 0, 0)`:
  at a function's entry the context holds every register, so it sets r0
  to r2 and r15 and leaves with `EXIT_UNWIND`, and Zakuro carries on from
  r15. The change returns to the pad update's caller; the pad isn't read
  for that frame. Mikado keeps some 33 KB that way, nothing to speak of.
  B in NAVI, after its first 60 frames, does the same (the actions read at
  the pad update's entry are the last frame's, so a press is seen once);
- from the field, the world map or a terminal, which free what they hold
  on their way out, it waits for them to be waiting on you, and puts them
  in the first of the phases they leave by (`by_phases` in the code):

  | Sequence | Its calc | Phase at | Waiting in | Leaves by |
  |---|---|---|---|---|
  | field | `f_001B7E78` | `[0x00447E28] + 0x24` | 0x15 | 0x6E to 0x71 |
  | world map | `f_001D3D40` | `[0x00447060] + 0xC` | 0x0B | 0x56, then 0x60 to 0x62 |
  | terminal | `f_001D98C4` | `[0x00432CE0] + 0x10` | 6 | 0x63 |

  Only from there: in the middle of an event or a line of dialogue
  (Burroughs' greeting is the terminal's phase 5) it waits. Most often they
  then end with nowhere to go, and the manager starts sequence 0 by
  itself. When they do change sequence instead (to the next map, a battle
  or an event), `smt4_debug_menu_leave`, patched in at the entry of
  `f_002C59B8` (before its budget check, as the drawing hooks below),
  makes that first change sequence 0.

The world map's 0x56 fades both screens out (`f_0029C660`, the fades at
`0x004D9758` and `0x004D976C`) and, once past frame 0x14 with the fade
done (`f_00289924`), looks up the place you chose to go to and sets the
location. The cheat holds it under frame 0x14 while it fades, and puts it
in 0x60 itself when the fade is done, so nothing's looked up; and as the
menu doesn't fade back in, as the next map would, the cheat starts its
fade-in. A terminal's 0x63 takes you to the terminal you chose unless the
byte at `+ 5` is set (the debug menu's TERMINAL has it set), when it's
Exit: the cheat sets it.

Leaving them at once, as the cheat did first, left behind the world map's
8.5 MB model, the field's map, or the terminal's room (3.6 MB): see LMAP
below.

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
eight places in the menu's draw (`f_001B1A88`), two in the file
chooser's (`f_002F8270`) and four in the save dialog's keyboard
(`f_002F2C30`): with r0 x, r1 y, r2 a colour and r3 the line.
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
**SAVE(EPL)** (in the list, `f_002E6F34`) and **SAVE(EP)** (the last row
of a part's EDIT, `f_00219C24`) can't save: the call that wrote the file is
gone. Each opens a dialog (`f_0025036C`), a keyboard for the file's name:
the name so far with its extension (the effect's, "009.EPL", or empty for
a part, ".EP"), A to Z, 0 to 9, - and _ on three rows, BS and OK. Up/Down
and Left/Right move, A types (BS deletes), and OK, with a name, sets the
dialog's result to 1; B to 2. Its four prints were taken out as the menus'
were, and are drawn again.

B goes back to the menu. OK is where it stops: the handler next asks
something that was taken out with the write, its call now a `mov r0, #0`
(`0x002E6FBC`, `0x00219CAC`), and on 0 it keeps the dialog open. The
dialog, its result 1, no longer reads the pad, so the keyboard stays up,
the cursor on OK, and nothing gets out of it: the editor is stuck until
the game is reset. Past that check the handler would close the dialog,
make the path (`effect_editor/` and the name with ".EPL", or
`effect_editor/ep/` with ".EP", with the loaded effect at `0x0044EA80 +
0x14` or the part at `+ 0x1C`) and call the writer, a `mov r0, r0` now.
EPL files have no header: they're the effect's structures as they are,
floats, counts and offsets.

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
(`0x001E4744`) and the game's main thread stops. The game puts it back
after each use, so a save further in has -1 there too (tried in Ueno).

So in this build, A on BIBLE opens a box beside the menu, "BIBLE mode",
with the five: Up/Down pick one (from the last one picked), B closes the
box, and A writes the mode and lets the menu start BIBLE as it would have.
While the box is open the menu's task doesn't run that frame (the drawing
hook takes its place, as the effect editor's does), so its own cursor
stays put and nothing else starts. The input is read as the game's own
checks read it (`f_002BFFBC`, `f_002B902C`): action n has been held for
`[0x004E3C58 + 4n]` frames, 1 the frame it's pressed, with A, B, Up and
Down actions 0, 1, 5 and 6 (the table at `0x004099C0`).

Each screen comes up and B goes back to the debug menu. In the prologue their lists
were empty; with a game in Ueno they have its demons:

- the Compendium lists the registered demons, and **summons them for 0
  Macca**: every cost reads 0, Mido asks "Summon Yoma Centaur for 0
  Macca?", and the demon joins with the Macca as it was. One you have
  already gets "You already have that demon in your possession.";
- Analyze lists the analyzed demons with their HP and MP;
- the Horde Compendium is empty, the Legion skills being cut;
- the encounter list, now headed "Shinjuku encounter list", lists demons
  with their Macca; Left and Right didn't change its map.

**QUEST CENTER** (sequence 16, `quest_center\qcMain.cpp`, state at
`[0x0044DB8C]`) is the hunters' quest desk, K's Tavern in Mikado or a
Hunter Association in Tokyo. The game starts it from one place, an event
script's command (`f_002FEB44`), with three words: the desk, a word of the
script's, and 0. Its start (`f_001A969C`) copies them to `0x0044DB90`,
`0x0044DB94` and `0x0044DB98`, and the desk (`f_00384304`) takes all three.
Started with none, as the debug menu does, the start:

- leaves the desk as it was, the one the save last went to (1, K's Tavern,
  in a new game; 6 in this project's games in Ueno);
- **switches story flags 0x50, 0x20, 0x5F, 0x143 and 0x157 on**
  (`f_002899C4`, as EVENT VIEW's "set its flag"), what they mean not
  worked out: a game saved after it keeps them;
- puts 1 in the last word, where the game puts 0. The desk (`f_00384304`,
  `f_00384AC8`) then neither draws nor updates its screen: a black screen.
  (2 there stays black too.) Its task also skips the change back to Mikado
  or the field when it's done (`0x001A9CB4`).

The desk number is a place: it's the name on the top screen, and it picks
the room (`quest_center/bg/...`, the people at the bar with it):

| Desk | Name | Room |
|---|---|---|
| 0 | Test | the Hunter Association's |
| 1 | K's Tavern | `k2_pub` |
| 2 to 8 | Shinjuku, Shibuya, Ikebukuro, Ginza, Ueno, Toyosu, Tennozu Hunter Association | `hunter_company` |
| 9 | Shinjuku Hunter Association | `hunter_company_law` |
| 10 to 13 | Kasumigaseki, Shinjuku, Shibuya, Ikebukuro Hunter Association | `hunter_company_chaos` |

The script's word goes to the desk (`+ 0x11`) and isn't read again. The
last word (`+ 0x21`) is 0 in the game, 1 from the debug start, and 2 is
another way of its own.

**In this build**, A on QUEST CENTER opens a box of the fourteen desks,
"QUEST CENTER desk", as BIBLE's opens its modes (below in "What the cheat
does" for how). A picks one, and when the menu changes to sequence 16,
`smt4_debug_menu_leave`, at the entry of `f_002C59B8`, gives the change
the three words the script would: the desk picked, 0 and 0, from
`0x0044DB90` itself (`f_002C59B8` copies them before the start copies them
back). So no flag is touched, and the desk comes up as in the game, room
and all: "Ah, welcome, prentice." at K's Tavern, the bartender's "What's
your pleasure?" and Heal, Examine bulletin board, Talk and Deliver at a
Hunter Association. Leaving it (B, "Come again.") it fades out and goes to
Mikado or the field, or just ends; either way the cheat sends it back to
the menu and fades the menu in.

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
