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
    LMAP = 0x08,     /* the world maps */
    TERMINAL = 0x0D,
    MIKADO = 0x0E,
};
/* frames a sequence has to have run for, so it's done loading: 2 s */
#define SETTLED 60

static uint8_t cached;
static uint64_t cached_at;
static uint8_t was_on;
/* turned on, and not gone yet */
static uint8_t pending;
/* the current sequence, and for how many frames */
static int32_t seen;
static uint32_t seen_for;

/* the sequences the game itself leaves from anywhere in them. leaving one
   that's mid-load or running a thread of its own (the add-on check right
   after booting, the title's intro, battles, the save screens) frees what
   it's still using, and the game crashes */
static int leavable(int32_t sequence) {
    switch (sequence) {
        case MAP: case LMAP: case TERMINAL: case MIKADO: return 1;
        default: return 0;
    }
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
    pending = 0;
    ctx->r[0] = START_MENU;
    ctx->r[1] = 0;
    ctx->r[2] = 0;
    /* r14 still returns to f_001078D8's caller */
    ctx->r[15] = CHANGE_SEQUENCE;
    ctx->thumb = 0;
    ctx->exit = EXIT_UNWIND;
    return 1;
}
