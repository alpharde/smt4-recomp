/* The developers' debug menu for Shin Megami Tensei IV (USA), reached from
 * Zakuro's cheat menu. See docs/DEBUG_MENU.md.
 *
 * The game is a list of sequences (scenes), a table of 25 at 0x00446E00
 * that f_00109624 hands to the sequence manager at 0x004E3F4C (+ 8 the
 * current one, + 0xC the next, -1 for none). f_002C59B8(id, arg, size)
 * changes to another: it sets the next one and ends the current one, and
 * the manager starts the next one once the current one has wound down.
 * Sequence 0 is "StartMenu" (f_00210640), the developers' menu of 20 items
 * at 0x00446F2C, each a name and the sequence it starts. It never draws
 * them; overrides/debugdraw.c draws them.
 *
 * Turning the [Debug Menu] cheat on asks for f_002C59B8(0, 0, 0), once,
 * from the field, the world maps, a terminal or Mikado.
 * tools/build/src/patch.rs calls smt4_debug_menu at the entry of the pad
 * update f_001078D8, once a frame; when it's time, it turns that call into
 * a call to f_002C59B8 instead, which returns to f_001078D8's caller: the
 * pad isn't read for that one frame. At a function's entry the context
 * holds every register, so the jump only has to set r0 to r2 and r15 and
 * leave with EXIT_UNWIND, which makes Zakuro carry on from r15.
 *
 * Not from the field, the world maps and the terminals, though: they free
 * what they hold in the phases they leave by, before they change sequence,
 * and changing it under them left their map or room loaded, with too
 * little memory for LMAP or MAP after. From those the cheat puts their calc
 * into the first of those phases instead (by_phases). Most often they then
 * end with nowhere to go, and the manager starts sequence 0 by itself; when
 * they do change sequence (to the next map, a battle, an event),
 * smt4_debug_menu_leave, called at the entry of f_002C59B8, makes it
 * sequence 0. Mikado is still left at once: it keeps some 33 KB.
 *
 * Also: B leaves NAVI, which has no way out of its own; and QUEST CENTER,
 * started from the menu with no arguments (which switches story flags on
 * and hides the desk), is given the desk picked in the menu's box
 * (overrides/debugdraw.c) as the game's script would, and sent back to the
 * menu when it's done.
 */

#include <stdint.h>
#include <time.h>
#include "overrides.h"

#define CTRL_DEBUG_MENU 0x004EFF09u
#define KEEP_MS 100

/* the sequence manager: its table, the current sequence, and the next one */
#define SEQ_TABLE 0x004E3F4Cu
#define SEQ_CURRENT 0x004E3F54u
#define SEQ_NEXT 0x004E3F58u
#define CHANGE_SEQUENCE 0x002C59B8u
enum {
    START_MENU = 0x00,
    MAP = 0x06,      /* the field: towns and dungeons */
    NAVI = 0x07,     /* the bottom screen's map on its own */
    LMAP = 0x08,     /* the world maps */
    TERMINAL = 0x0D,
    MIKADO = 0x0E,
    QUEST_CENTER = 0x10,
};
/* frames a sequence has to have run for, so it's done loading: 2 s */
#define SETTLED 60

/* the field's state, with its calc's phase at + 0x24 and the frame in it at
   + 0x28; 0x15 it's walking about (its menu included), 0x6E the first of
   the phases it leaves by (0x6E to 0x71, f_001B7E78) */
#define FIELD_STATE 0x00447E28u
#define FIELD_PHASE 0x24u
#define FIELD_IDLE 0x15u
#define FIELD_LEAVE 0x6Eu
/* the world map's, phase at + 0xC and frame at + 0x10; 0x0B it's waiting
   for you, 0x56 the first of the phases it leaves by (f_001D3D40). 0x56
   fades out at its frame 0x10 and, past frame 0x14 with the fade done,
   looks up the place you chose to go to (f_0027DA20) and goes on to 0x60
   (or 0x57); 0x60 to 0x62 free the map and change sequence. The cheat
   holds 0x56 under frame 0x14 while it fades, and puts it in 0x60 itself
   once the fade is done, so nothing's looked up */
#define LMAP_STATE 0x00447060u
#define LMAP_PHASE 0x0Cu
#define LMAP_IDLE 0x0Bu
#define LMAP_LEAVE 0x56u
#define LMAP_FADE_FROM 0x11u
#define LMAP_FADE_HOLD 0x13u
#define LMAP_FREE 0x60u
/* the two screens' fades (f_0029C660 starts one, f_00289924 says both are
   done): + 4 the frames gone, + 0x10 the state, 0 none and 3 done */
#define FADE_TOP 0x004D9758u
#define FADE_BOTTOM 0x004D976Cu
/* a terminal's, phase at + 0x10 and frame at + 0x14; 6 it's waiting for
   you, 0x63 the phase it leaves by (f_001D98C4), which frees the room and,
   with the byte at + 5 set (as the debug menu's TERMINAL has it), ends
   without changing sequence: Exit. With it 0, it'd take you to the terminal
   chosen, the location changed */
#define TERMINAL_STATE 0x00432CE0u
#define TERMINAL_PHASE 0x10u
#define TERMINAL_IDLE 0x06u
#define TERMINAL_LEAVE 0x63u
#define TERMINAL_EXIT 0x05u

/* the sequences that free what they hold in the phases they leave by: the
   pointer to their state, where their phase is in it (the frame in it
   follows), the phase they wait for you in, the first they leave by */
static const struct {
    int32_t sequence;
    uint32_t state, phase, idle, leave;
} by_phases[] = {
    {MAP, FIELD_STATE, FIELD_PHASE, FIELD_IDLE, FIELD_LEAVE},
    {LMAP, LMAP_STATE, LMAP_PHASE, LMAP_IDLE, LMAP_LEAVE},
    {TERMINAL, TERMINAL_STATE, TERMINAL_PHASE, TERMINAL_IDLE, TERMINAL_LEAVE},
};

/* frames to give one of them to change sequence once it's leaving: 10 s */
#define LEAVE_WITHIN 600

static uint8_t cached;
static uint64_t cached_at;
static uint8_t was_on;
/* turned on, and not gone yet */
static uint8_t pending;
/* the current sequence, and for how many frames */
static int32_t seen;
static uint32_t seen_for;
/* the sequence leaving for the menu by its own phases, or -1, and since;
   and whether its change of sequence was made the menu already */
static int32_t leaving = -1;
static uint32_t leaving_for;
static uint8_t redirected;

/* the sequences the game itself leaves from anywhere in them, and NAVI,
   which nothing leaves (its own end frees its little). leaving one that's
   mid-load or running a thread of its own (the add-on check right after
   booting, the title's intro, battles, the save screens) frees what it's
   still using, and the game crashes */
static int leavable(int32_t sequence) {
    switch (sequence) {
        case MAP: case NAVI: case LMAP: case TERMINAL: case MIKADO: return 1;
        default: return 0;
    }
}

/* QUEST CENTER's desk and the two words after it (0x0044DB88 + 8): the
   game's script command (f_002FEB44) starts it with {desk, a word of the
   script's, 0}, which the start (f_001A969C) copies there; with no
   arguments, as the debug menu starts it, it leaves the desk as it was,
   switches story flags 0x50, 0x20, 0x5F, 0x143 and 0x157 on and puts 1 in
   the last word, which hides the desk */
#define QUEST_DESK 0x0044DB90u
/* the desk picked in the debug menu's box (overrides/debugdraw.c), or -1 */
extern int32_t smt4_quest_desk;
/* QUEST CENTER started from the menu with a desk of ours, 1 on its way and
   2 running: when it's done it fades out and goes to Mikado or the field,
   which is made the menu again (or, from some desks, just ends) */
static uint8_t quest_from_menu;
/* the screens left faded out for the next sequence, which would fade them
   back in: the menu doesn't, so the cheat does once it's there */
static uint8_t fade_in_menu;

/* the game's actions (see overrides/debugdraw.c): + 4 * n the frames action
   n has been held, 1 the frame it was pressed. Read at the pad update's
   entry, they're the last frame's */
#define ACTIONS 0x004E3C58u
#define INPUT_STATE 0x004650A0u
#define ACT_B 1

static int pressed(Context *ctx, int action) {
    return !(mem_read32(ctx, INPUT_STATE + 8) & 1) && mem_read32(ctx, ACTIONS + 4u * action) == 1;
}

/* this call of the pad update made one to f_002C59B8(0, 0, 0) */
static int go_to_menu(Context *ctx) {
    ctx->r[0] = START_MENU;
    ctx->r[1] = 0;
    ctx->r[2] = 0;
    /* r14 still returns to f_001078D8's caller */
    ctx->r[15] = CHANGE_SEQUENCE;
    ctx->thumb = 0;
    ctx->exit = EXIT_UNWIND;
    return 1;
}

/* milliseconds from a steady clock. timespec_get isn't in the older msvcrt
   MinGW-w64 (MSYS2's mingw64), only in UCRT ones, so ask Windows (#15) */
#ifdef _WIN32
unsigned long long __stdcall GetTickCount64(void);
static uint64_t now_ms(void) {
    return GetTickCount64();
}
#else
static uint64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}
#endif

/* f_0029C660(screen, frames, alpha): a fade of that screen to alpha (255
   black, 0 clear) over that many frames */
static void fade(Context *ctx, uint32_t fade, uint32_t frames, uint32_t alpha) {
    mem_write32(ctx, fade + 8, frames);
    mem_write32(ctx, fade + 4, 0);
    mem_write8(ctx, fade + 0x10, 1);
    mem_write32(ctx, fade + 0xC, alpha);
}

static int faded(Context *ctx, uint32_t fade) {
    uint8_t state = mem_read8(ctx, fade + 0x10);
    return state == 0 || (state == 3 && (int32_t)mem_read32(ctx, fade + 4) >= 1);
}

/* the world map on its way out: past its fade-out, on to freeing its map,
   never to where you chose to go */
static void lmap_leaving(Context *ctx) {
    uint32_t state = mem_read32(ctx, LMAP_STATE);
    if (!state || mem_read32(ctx, state + LMAP_PHASE) != LMAP_LEAVE)
        return;
    uint32_t frame = mem_read32(ctx, state + LMAP_PHASE + 4);
    if (frame < LMAP_FADE_FROM)
        return;
    if (faded(ctx, FADE_TOP) && faded(ctx, FADE_BOTTOM)) {
        mem_write32(ctx, state + LMAP_PHASE, LMAP_FREE);
        mem_write32(ctx, state + LMAP_PHASE + 4, 0);
    } else if (frame > LMAP_FADE_HOLD) {
        mem_write32(ctx, state + LMAP_PHASE + 4, LMAP_FADE_HOLD);
    }
}

/* whether the cheat is on; the byte is cleared after reading, as in
 * multipliers.c, since Zakuro doesn't undo a cheat that's turned off */
static int on(Context *ctx) {
    uint8_t value = mem_read8(ctx, CTRL_DEBUG_MENU);
    uint64_t now = now_ms();
    if (value) {
        cached = value;
        cached_at = now;
        mem_write8(ctx, CTRL_DEBUG_MENU, 0);
        return 1;
    }
    if (cached && now - cached_at < KEEP_MS)
        return 1;
    cached = 0;
    return 0;
}

/* at the entry of f_001078D8: 1 when it set up the jump to f_002C59B8, and
 * the patched code leaves at once */
int smt4_debug_menu(Context *ctx) {
    int now = on(ctx);
    if (now && !was_on)
        pending = 1;
    if (!now)
        pending = 0;
    was_on = (uint8_t)now;
    /* before the manager is set up, its current sequence reads as 0 */
    if (!mem_read32(ctx, SEQ_TABLE))
        return 0;
    int32_t current = (int32_t)mem_read32(ctx, SEQ_CURRENT);
    int32_t next = (int32_t)mem_read32(ctx, SEQ_NEXT);
    if (current != seen) {
        seen = current;
        seen_for = 0;
    } else if (seen_for < SETTLED) {
        seen_for++;
    }
    /* there, or gone elsewhere, or taking too long; -1 is between two */
    if (leaving >= 0 && current != -1 && (current != leaving || ++leaving_for > LEAVE_WITHIN)) {
        /* the world map fades out, as for the next map */
        if (current == START_MENU && leaving == LMAP)
            fade_in_menu = 1;
        leaving = -1;
    }
    /* set only on the way to the menu, which is always where it goes */
    if (fade_in_menu && current == START_MENU) {
        fade(ctx, FADE_TOP, 10, 0);
        fade(ctx, FADE_BOTTOM, 10, 0);
        fade_in_menu = 0;
    }
    if (leaving == LMAP)
        lmap_leaving(ctx);
    if (quest_from_menu == 1 && current == QUEST_CENTER)
        quest_from_menu = 2;
    if (quest_from_menu == 2 && current == START_MENU) {
        quest_from_menu = 0;
        fade_in_menu = 1;
    }
    if (current != START_MENU && current != QUEST_CENTER && current != -1)
        quest_from_menu = 0;
    /* B leaves NAVI, which has no way out of its own */
    if (current == NAVI && next == -1 && seen_for >= SETTLED && pressed(ctx, ACT_B)) {
        pending = 0;
        return go_to_menu(ctx);
    }
    if (!pending)
        return 0;
    if (current == START_MENU) {
        pending = 0;
        return 0;
    }
    /* elsewhere, or changing already: wait to get to one of them, so a
       cheat left on goes there once a game is loaded */
    if (!leavable(current) || next != -1 || seen_for < SETTLED)
        return 0;
    for (unsigned i = 0; i < sizeof by_phases / sizeof by_phases[0]; i++) {
        if (by_phases[i].sequence != current)
            continue;
        uint32_t state = mem_read32(ctx, by_phases[i].state);
        uint32_t phase = by_phases[i].phase;
        /* only from where it's waiting on you: not mid-event or loading */
        if (!state || mem_read32(ctx, state + phase) != by_phases[i].idle)
            return 0;
        mem_write32(ctx, state + phase, by_phases[i].leave);
        mem_write32(ctx, state + phase + 4, 0);
        if (current == TERMINAL)
            mem_write8(ctx, state + TERMINAL_EXIT, 1);
        pending = 0;
        leaving = current;
        leaving_for = 0;
        redirected = 0;
        return 0;
    }
    pending = 0;
    return go_to_menu(ctx);
}

/* at the entry of f_002C59B8(sequence, arguments, their size), before its
 * budget check: 1 when it changed r0 to r2, which the patched code takes
 * up. Two changes:
 * - the sequence leaving for the menu by its own phases changes sequence:
 *   to sequence 0 instead. With nowhere to go, they end without one, and
 *   the manager starts sequence 0 by itself;
 * - the menu starts QUEST CENTER: with the desk from its box and two 0
 *   words, as the game's script would, from QUEST_DESK itself (the start
 *   copies them back where they are); and when that QUEST CENTER is done
 *   and goes to Mikado or the field, to sequence 0 instead */
int smt4_debug_menu_leave(Context *ctx) {
    int32_t current = (int32_t)mem_read32(ctx, SEQ_CURRENT);
    int32_t to = (int32_t)ctx->r[0];
    if (to == QUEST_CENTER && current == START_MENU && !ctx->r[1]) {
        if (smt4_quest_desk >= 0)
            mem_write32(ctx, QUEST_DESK, (uint32_t)smt4_quest_desk);
        mem_write32(ctx, QUEST_DESK + 4, 0);
        mem_write32(ctx, QUEST_DESK + 8, 0);
        ctx->r[1] = QUEST_DESK;
        ctx->r[2] = 12;
        quest_from_menu = 1;
        return 1;
    }
    if (quest_from_menu && current == QUEST_CENTER && (to == MAP || to == MIKADO)) {
        /* on to the menu, which fades back in once it's there */
    } else if (leaving < 0 || redirected || current != leaving) {
        return 0;
    } else {
        redirected = 1;
    }
    ctx->r[0] = START_MENU;
    ctx->r[1] = 0;
    ctx->r[2] = 0;
    return 1;
}
