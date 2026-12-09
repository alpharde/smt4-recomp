/* Noclip for Shin Megami Tensei IV (USA), chosen from Zakuro's cheat menu.
 * See docs/NOCLIP.md.
 *
 * The game still has its developers' noclip: a byte at 0x0049FCE8 (the
 * field state at 0x0049F91C, + 0x3CC) that, while it's set, makes the
 * player's update skip the wall collision (f_0027F6FC) and gravity, and the
 * field skip its actions (menu, examining, the look-around camera). The
 * shipped game never sets it, so tools/build/src/patch.rs adds two calls:
 *
 * - smt4_noclip_frame, right after the game reads the pad each frame
 *   (0x001078EC), keeps the byte set while the [Noclip] cheat is on, and
 *   clear while it's off.
 * - smt4_noclip_walk, in both of the player's update functions where the
 *   player has control (0x001FA958, field and dungeons, and 0x002FBA54),
 *   moves the player up while D-pad Up is held and down while D-pad Down
 *   is, as the developers' noclip did. Those two do nothing in the field
 *   while the byte is set, and anywhere else (menus, battles) this isn't
 *   called, so they still work there.
 *
 * The player's position is a float x, y, z at + 0x28 in the player, whose
 * address is at 0x00447E88; y is up.
 */

#include <stdint.h>
#include <string.h>
#include <time.h>
#include "overrides.h"

#define CTRL_NOCLIP 0x004EFF08u
#define KEEP_MS 100

/* the developers' noclip byte, field state 0x0049F91C + 0x3CC */
#define NOCLIP_BYTE 0x0049FCE8u
/* the player's address, its y in it, and how fast it's falling, which the
   game takes off y each update and zeroes on landing */
#define PLAYER 0x00447E88u
#define PLAYER_Y 0x2Cu
#define PLAYER_FALL 0x68u
#define START_FALL 1.0f
/* the pad as the game read it this frame, nn::hid::PadStatus: hold first */
#define PAD_HOLD 0x004E3C28u
/* the game's input state, whose bit 0 locks the pad (it reads a zeroed
   one instead) */
#define INPUT_LOCK 0x004650A8u
#define PAD_UP 0x40u
#define PAD_DOWN 0x80u

/* units per update (the game updates the field 30 times a second); walking
   is about 20, so flying starts slow, for small steps, and speeds up while
   held */
#define SPEED_FROM 4.0f
#define SPEED_STEP 1.0f
#define SPEED_TO 24.0f

static uint8_t cached;
static uint64_t cached_at;
/* whether noclip is on, the byte kept set */
static uint8_t set_byte;
static float speed;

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
    uint8_t value = mem_read8(ctx, CTRL_NOCLIP);
    uint64_t now = now_ms();
    if (value) {
        cached = value;
        cached_at = now;
        mem_write8(ctx, CTRL_NOCLIP, 0);
        return 1;
    }
    if (cached && now - cached_at < KEEP_MS)
        return 1;
    cached = 0;
    return 0;
}

/* once a frame, after the game reads the pad */
void smt4_noclip_frame(Context *ctx) {
    if (on(ctx)) {
        /* every frame, since the game clears it when a map loads */
        mem_write8(ctx, NOCLIP_BYTE, 1);
        set_byte = 1;
        return;
    }
    if (set_byte) {
        /* standing still, the game only lets the player fall while it's
           already falling, so turned off in the air it would hover until
           they walk: start the fall */
        uint32_t player = mem_read32(ctx, PLAYER);
        float fall = START_FALL;
        uint32_t bits;
        memcpy(&bits, &fall, 4);
        if (player && mem_read32(ctx, player + PLAYER_FALL) == 0)
            mem_write32(ctx, player + PLAYER_FALL, bits);
        set_byte = 0;
    }
    /* the shipped game never sets it, so a set one is this one's: left
       on when the cheat went off, or in a state saved while it was on */
    if (mem_read8(ctx, NOCLIP_BYTE))
        mem_write8(ctx, NOCLIP_BYTE, 0);
}

/* each update in which the player has control */
void smt4_noclip_walk(Context *ctx) {
    if (!set_byte)
        return;
    uint32_t hold = mem_read32(ctx, PAD_HOLD);
    if (mem_read32(ctx, INPUT_LOCK) & 1)
        hold = 0;
    int dir = ((hold & PAD_UP) ? 1 : 0) - ((hold & PAD_DOWN) ? 1 : 0);
    if (!dir) {
        speed = 0.0f;
        return;
    }
    speed = speed < SPEED_FROM ? SPEED_FROM : speed + SPEED_STEP;
    if (speed > SPEED_TO)
        speed = SPEED_TO;
    uint32_t player = mem_read32(ctx, PLAYER);
    if (!player)
        return;
    uint32_t bits = mem_read32(ctx, player + PLAYER_Y);
    float y;
    memcpy(&y, &bits, 4);
    y += dir * speed;
    memcpy(&bits, &y, 4);
    mem_write32(ctx, player + PLAYER_Y, bits);
}

/* for the program's overlay, which says when it goes on and off */
uint8_t smt4_noclip_on(void) {
    return set_byte;
}
