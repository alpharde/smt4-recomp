/* Draws what the developers' debug screens lost, for Shin Megami Tensei IV
 * (USA). See docs/DEBUG_MENU.md.
 *
 * The shipped game kept its debug screens' logic but not their drawing: the
 * debug menu (StartMenu, f_00210640) never had any, EVENT VIEW's and the
 * sound test's draw tasks are empty functions, and the effect editor (EPL
 * EDITOR) lost its menus' text and its file list (at the end). Their state
 * is all there, so this draws it again, with the game's own debug drawing,
 * the one its battle debug menu still uses (AsdListBox's draw, f_001FE590):
 *
 *   f_002C1D3C([0x0044EA00], 0)  resets the 2D state;
 *   f_002B7A10                   fills a rectangle: r0 to r3 point at the
 *                                corners' RGBA (float[4] each), s0 to s3
 *                                are x, y, width and height, s4 the depth;
 *   f_002AEFC8                   writes a line: r0 a colour of the table at
 *                                0x00409430 (0 white), r1 the text, s0 and
 *                                s1 x and y, in the debug font;
 *
 * in AsdListBox's style 0 (0x00409B60): rows 13 high, a blue title bar, the
 * picked row green.
 *
 * Calling into the game from a hook needs care: the generated code keeps
 * registers in C locals, and a call can stop partway (its budget, an svc)
 * and be carried on later by Zakuro. So the calls are made from the entry
 * of a function the screen runs each frame (its task, or its draw task),
 * where the context holds every register, one at a time: the hook saves
 * the registers, sets one call up
 * with r14 pointing back at that entry and leaves with EXIT_UNWIND, which
 * makes Zakuro carry on from r15. When the call returns there, the entry
 * runs again and the hook sets up the next one; after the last, it puts
 * the registers back and the function runs as it was called. No C stack
 * is held across a call. Strings go in 64 bytes below the stack pointer,
 * one at a time.
 *
 * tools/build/src/patch.rs adds the calls at each function's entry, before
 * its first block's budget check; each returns 0 to carry on, 1 when a call
 * is set up (the patched code leaves at once) and 2 when the registers were
 * put back (it reloads them). Before the check, as Zakuro runs a block it
 * hasn't the budget for in its interpreter, an instruction at a time: a
 * return to the entry then would run the function's own first instructions
 * in the middle of the drawing. That happens when other threads are ready
 * to run, which shortens the budget (the effect editor, with the field
 * still loading behind it, crashed after a while without it).
 *
 * A function that goes on after its drawing can be stopped for its budget
 * right after, and its entry run again: the drawing is done for that call,
 * so the entry goes on (done), until a second call in the function, after
 * the check, says it ran (smt4_debug_draw_ran). */

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "overrides.h"

#define RESET_2D 0x002C1D3Cu
#define RECT 0x002B7A10u
#define TEXT 0x002AEFC8u
#define DRAW_STATE 0x0044EA00u
#define BIND_SCREEN 0x002C3BA8u

/* the debug font's cell, and AsdListBox's rows */
#define CHAR_W 10.0f
#define ROW 13.0f
#define INSET 2.0f
/* style 0 */
#define BG 0x101010FFu
#define BORDER 0x808080FFu
#define PICK 0x208020FFu
#define TITLE_BAR 0x000080FFu

/* below the stack pointer: a colour, then a string */
#define SCRATCH 0x60u
#define LINE 64u

typedef struct {
    uint32_t entry;
    /* the drawing takes the function's place: once it's drawn, the
       function returns 0 to its caller without running */
    uint8_t replace;
    uint8_t running;
    /* drawn for this call of the function, which hasn't gone on yet */
    uint8_t done;
    uint32_t step;
    /* r0 as the last call returned */
    uint32_t last;
    uint32_t saved_r[16];
    uint8_t saved_flags[4];
} Site;

/* one frame's drawing for a screen, as a list of calls: each helper sets
 * up its call when its turn (the step) has come and says so */
typedef struct {
    Context *ctx;
    uint32_t step, n, scratch;
    /* r0 as the function was called: for a task, its handle */
    uint32_t arg;
    /* r0 as the last call returned */
    uint32_t last;
} Prog;

/* the task a task was made under, as f_002C0AC8 and f_002C4460 find them:
 * the tasks are lists in a table at [0x004E3CF4], 8 bytes an entry, picked
 * by the handle's top 12 bits (the priority); a task has its handle's low
 * 20 bits at + 0x24, its whole handle at + 0x28, the next one at + 0x4C
 * and, once f_002C4460 made it another's child, that one at + 0x54. A
 * screen's draw tasks are its calc task's children. */
#define TASKS 0x004E3CF4u

static uint32_t task_parent(Context *ctx, uint32_t handle) {
    uint32_t table = mem_read32(ctx, TASKS);
    if (!table)
        return 0;
    uint32_t task = mem_read32(ctx, table + 8 * (handle >> 20));
    for (int guard = 0; task && guard < 4096; guard++) {
        if (mem_read32(ctx, task + 0x24) == (handle & 0xFFFFFu)) {
            uint32_t parent = mem_read32(ctx, task + 0x54);
            return parent ? mem_read32(ctx, parent + 0x28) : 0;
        }
        task = mem_read32(ctx, task + 0x4C);
    }
    return 0;
}

static uint32_t float_bits(float f) {
    uint32_t bits;
    memcpy(&bits, &f, 4);
    return bits;
}

static int turn(Prog *p) {
    return p->n++ == p->step;
}

/* a draw task's first call: the render target of the screen being drawn,
 * f_002C3BA8([0x0044EA00]), as the game's own draw tasks do (the staff
 * roll's, f_002E07AC) */
static int bind_screen(Prog *p) {
    if (!turn(p))
        return 0;
    p->ctx->r[0] = mem_read32(p->ctx, DRAW_STATE);
    p->ctx->r[15] = BIND_SCREEN;
    return 1;
}

/* a call to one of the game's functions, with no arguments */
static int call(Prog *p, uint32_t function) {
    if (!turn(p))
        return 0;
    p->ctx->r[15] = function;
    return 1;
}

static int reset_2d(Prog *p) {
    if (!turn(p))
        return 0;
    p->ctx->r[0] = mem_read32(p->ctx, DRAW_STATE);
    p->ctx->r[1] = 0;
    p->ctx->r[15] = RESET_2D;
    return 1;
}

static int rect(Prog *p, uint32_t rgba, float x, float y, float w, float h) {
    if (!turn(p))
        return 0;
    Context *ctx = p->ctx;
    for (int i = 0; i < 4; i++)
        mem_write32(ctx, p->scratch + 4u * i, float_bits(((rgba >> (24 - 8 * i)) & 0xFF) / 255.0f));
    for (int i = 0; i < 4; i++)
        ctx->r[i] = p->scratch;
    ctx->vfp[0] = float_bits(x);
    ctx->vfp[1] = float_bits(y);
    ctx->vfp[2] = float_bits(w);
    ctx->vfp[3] = float_bits(h);
    ctx->vfp[4] = float_bits(0.0f);
    ctx->r[15] = RECT;
    return 1;
}

/* a line of the game's memory, as it is */
static int text_at(Prog *p, uint32_t string, float x, float y) {
    if (!turn(p))
        return 0;
    Context *ctx = p->ctx;
    ctx->r[0] = 0;
    ctx->r[1] = string;
    ctx->vfp[0] = float_bits(x);
    ctx->vfp[1] = float_bits(y);
    ctx->r[15] = TEXT;
    return 1;
}

/* a line of ours, written below the stack first */
static int textf(Prog *p, float x, float y, const char *format, ...) {
    if (p->n != p->step) {
        p->n++;
        return 0;
    }
    char line[LINE];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    uint32_t at = p->scratch + 16;
    for (uint32_t i = 0; i < LINE; i++) {
        mem_write8(p->ctx, at + i, (uint8_t)line[i]);
        if (!line[i])
            break;
    }
    return text_at(p, at, x, y);
}

/* a box of `rows` rows under a title bar, AsdListBox's way; `pick` is the
 * row to show picked, or -1. Rectangles go before any text: the game draws
 * those queued after a line under the ones before it (behind the box) */
static int box_rects(Prog *p, float x, float y, float w, int rows, int pick) {
    float h = ROW * (rows + 1) + 2 * INSET;
    if (rect(p, BORDER, x - 1, y - 1, w + 2, h + 2)) return 1;
    if (rect(p, BG, x, y, w, h)) return 1;
    if (rect(p, TITLE_BAR, x + 1, y + 1, w - 2, ROW + 1)) return 1;
    if (pick >= 0 && rect(p, PICK, x + 1, y + INSET + ROW * (pick + 1) + 1, w - 2, ROW)) return 1;
    return 0;
}

static int box(Prog *p, float x, float y, float w, int rows, int pick) {
    if (reset_2d(p)) return 1;
    return box_rects(p, x, y, w, rows, pick);
}

static int title(Prog *p, float x, float y, const char *title) {
    return textf(p, x + INSET, y + INSET, "%s", title);
}

static float row_y(float y, int row) {
    return y + INSET + ROW * (row + 1);
}

/* runs a screen's drawing from its function's entry */
static int run(Context *ctx, Site *site, int (*program)(Prog *)) {
    if (!site->running && site->done) {
        site->done = 0;
        return 0;
    }
    if (site->running) {
        /* back from a call, with the stack where it was set up; anything
           else is a new frame's call (a state loaded meanwhile, say) */
        if (ctx->r[13] != site->saved_r[13] - SCRATCH) {
            site->running = 0;
        } else {
            site->step++;
            site->last = ctx->r[0];
        }
    }
    if (!site->running) {
        memcpy(site->saved_r, ctx->r, sizeof site->saved_r);
        site->saved_flags[0] = ctx->n;
        site->saved_flags[1] = ctx->z;
        site->saved_flags[2] = ctx->c;
        site->saved_flags[3] = ctx->v;
        site->step = 0;
    }
    Prog p = { ctx, site->step, 0, site->saved_r[13] - SCRATCH, site->saved_r[0], site->last };
    ctx->r[13] = p.scratch;
    if (program(&p)) {
        site->running = 1;
        ctx->r[14] = site->entry;
        ctx->thumb = 0;
        ctx->exit = EXIT_UNWIND;
        return 1;
    }
    int ran = site->running;
    memcpy(ctx->r, site->saved_r, sizeof site->saved_r);
    ctx->n = site->saved_flags[0];
    ctx->z = site->saved_flags[1];
    ctx->c = site->saved_flags[2];
    ctx->v = site->saved_flags[3];
    site->running = 0;
    if (ran && site->replace) {
        ctx->r[0] = 0;
        ctx->r[15] = site->saved_r[14] & ~1u;
        ctx->thumb = site->saved_r[14] & 1u;
        ctx->exit = EXIT_UNWIND;
        return 1;
    }
    site->done = (uint8_t)ran;
    return ran ? 2 : 0;
}

/* ---- the debug menu ------------------------------------------------------
 * StartMenu, f_00210640, sequence 0: its state is at 0x004E3F64, + 4 the
 * items (a name and a sequence, 8 bytes each), + 8 how many, + 0xC the one
 * picked. Up/Down move by one, Right/Left by 25, A starts the item. */

#define MENU_ITEMS 0x004E3F68u
#define MENU_COUNT 0x004E3F6Cu
#define MENU_PICKED 0x004E3F70u
#define MENU_ROWS 16

/* Two items need what the game sets before starting them, and get a box of
 * choices beside the menu instead: A on one opens it, Up/Down pick (from
 * the last one picked), B closes it, and A takes the choice and lets
 * StartMenu start the item as it would have. While a box is open StartMenu
 * doesn't run, so it neither moves its own cursor nor starts anything.
 *
 * - BIBLE (sequence 12) needs a mode at 0x0043DA14, which the game's own
 *   commands set before starting it, and stops the game with the -1 it
 *   otherwise has: the box sets it.
 * - QUEST CENTER (sequence 16) needs a desk, which the game's script
 *   command (f_002FEB44) passes it with two more words; started with none,
 *   as the menu does, it switches story flags on and hides the desk. The
 *   box picks the desk, and overrides/debugmenu.c passes it on
 *   (smt4_quest_desk). */
#define BIBLE_SEQUENCE 12u
#define BIBLE_MODE 0x0043DA14u
#define QUEST_CENTER_SEQUENCE 16u

typedef struct {
    uint32_t sequence;
    const char *title;
    int count;
    const char *labels[14];
    int32_t values[14];
    int pick;
} Picker;

static Picker pickers[] = {
    {BIBLE_SEQUENCE, "BIBLE mode", 5,
     {"Compendium", "Register", "Analyze", "Horde Compendium", "Encounter list"},
     {0, 1, 2, 3, 4}, 0},
    /* the desks, by the name each shows: K's Tavern in Mikado and Tokyo's
       Hunter Associations, 0 the developers' "Test". The number also picks
       the room's kind (f_00384304): 1 K's Tavern, 9 its Law version, 10 to
       13 its Chaos version (quest_center/bg/hunter_company_law and _chaos),
       any other the Hunter Association. A new game has 1 */
    {QUEST_CENTER_SEQUENCE, "QUEST CENTER desk", 14,
     {"Test", "K's Tavern", "Shinjuku", "Shibuya", "Ikebukuro", "Ginza", "Ueno",
      "Toyosu", "Tennozu", "Shinjuku, Law", "Kasumigaseki, Chaos", "Shinjuku, Chaos",
      "Shibuya, Chaos", "Ikebukuro, Chaos"},
     {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13}, 1},
};
#define PICKERS ((int)(sizeof pickers / sizeof pickers[0]))

/* the box open, or none */
static Picker *open_picker;

/* the desk QUEST CENTER was last given from its box, or -1 */
int32_t smt4_quest_desk = -1;

/* the game's actions, as f_002BFFBC and f_002B902C read them: + 4 * n the
 * frames action n has been held (1 the frame it's pressed), from the table
 * at 0x004099C0 (0 A, 1 B, 5 Up, 6 Down); none while bit 0 of + 8 in the
 * input state is set, and held ones repeat after + 0xC frames, every + 0x10 */
#define ACTIONS 0x004E3C58u
#define INPUT_STATE 0x004650A0u
enum { ACT_A = 0, ACT_B = 1, ACT_UP = 5, ACT_DOWN = 6 };

static int pressed(Context *ctx, int action) {
    if (mem_read32(ctx, INPUT_STATE + 8) & 1)
        return 0;
    return mem_read32(ctx, ACTIONS + 4u * action) == 1;
}

static int repeated(Context *ctx, int action) {
    if (pressed(ctx, action))
        return 1;
    if (mem_read32(ctx, INPUT_STATE + 8) & 1)
        return 0;
    uint32_t held = mem_read32(ctx, ACTIONS + 4u * action);
    uint32_t delay = mem_read32(ctx, INPUT_STATE + 0xC), every = mem_read32(ctx, INPUT_STATE + 0x10);
    return held > delay && every && (held - delay) % every == 0;
}

static void picked(Context *ctx, Picker *picker) {
    int32_t value = picker->values[picker->pick];
    if (picker->sequence == BIBLE_SEQUENCE)
        mem_write32(ctx, BIBLE_MODE, (uint32_t)value);
    else if (picker->sequence == QUEST_CENTER_SEQUENCE)
        smt4_quest_desk = value;
}

/* once a frame, before StartMenu reads its input: 1 when StartMenu
 * shouldn't run this frame */
static int picker_input(Context *ctx) {
    uint32_t items = mem_read32(ctx, MENU_ITEMS);
    uint32_t count = mem_read32(ctx, MENU_COUNT);
    uint32_t picked_item = mem_read32(ctx, MENU_PICKED);
    Picker *picker = NULL;
    if (items && picked_item < count) {
        uint32_t sequence = mem_read32(ctx, items + 8 * picked_item + 4);
        for (int i = 0; i < PICKERS; i++)
            if (pickers[i].sequence == sequence)
                picker = &pickers[i];
    }
    if (!picker) {
        open_picker = NULL;
        return 0;
    }
    if (open_picker != picker) {
        open_picker = NULL;
        if (!pressed(ctx, ACT_A))
            return 0;
        open_picker = picker;
        return 1;
    }
    if (pressed(ctx, ACT_B)) {
        open_picker = NULL;
        return 1;
    }
    if (pressed(ctx, ACT_A)) {
        /* StartMenu sees the same A and starts the item */
        picked(ctx, picker);
        open_picker = NULL;
        return 0;
    }
    if (repeated(ctx, ACT_UP))
        picker->pick = (picker->pick + picker->count - 1) % picker->count;
    if (repeated(ctx, ACT_DOWN))
        picker->pick = (picker->pick + 1) % picker->count;
    return 1;
}

static int start_menu(Prog *p) {
    Context *ctx = p->ctx;
    uint32_t items = mem_read32(ctx, MENU_ITEMS);
    uint32_t count = mem_read32(ctx, MENU_COUNT);
    uint32_t picked_item = mem_read32(ctx, MENU_PICKED);
    if (!items || !count || count > 64 || picked_item >= count)
        return 0;
    uint32_t shown = count < MENU_ROWS ? count : MENU_ROWS;
    /* the rows scroll to keep the picked one in sight */
    uint32_t first = picked_item < shown / 2 ? 0 : picked_item - shown / 2;
    if (first + shown > count)
        first = count - shown;
    const float x = 8, y = 6;
    /* an item's choices, beside it: the box's rectangles before any line */
    const Picker *box_of = open_picker;
    /* as wide as its widest line, "NN label" */
    float bw = 0;
    for (int row = 0; box_of && row < box_of->count; row++) {
        float w = CHAR_W * (float)(3 + strlen(box_of->labels[row])) + 2 * INSET;
        if (w > bw)
            bw = w;
    }
    if (box_of && CHAR_W * (float)strlen(box_of->title) + 2 * INSET > bw)
        bw = CHAR_W * (float)strlen(box_of->title) + 2 * INSET;
    const float bx = 174;
    if (box(p, x, y, 162, (int)shown, (int)(picked_item - first))) return 1;
    if (box_of && box_rects(p, bx, y, bw, box_of->count, box_of->pick)) return 1;
    if (title(p, x, y, "Start Menu")) return 1;
    for (uint32_t row = 0; row < shown; row++)
        if (text_at(p, mem_read32(ctx, items + 8 * (first + row)), x + INSET, row_y(y, (int)row))) return 1;
    if (box_of) {
        if (title(p, bx, y, box_of->title)) return 1;
        for (int row = 0; row < box_of->count; row++)
            if (textf(p, bx + INSET, row_y(y, row), "%2d %s", box_of->values[row], box_of->labels[row])) return 1;
    }
    return 0;
}

static Site start_menu_site = { .entry = 0x00210640u };

int smt4_draw_start_menu(Context *ctx) {
    Site *site = &start_menu_site;
    /* a new frame's call: the input first, then the drawing in its place
       while a box is open */
    if (!site->running && !site->done)
        site->replace = (uint8_t)picker_input(ctx);
    return run(ctx, site, start_menu);
}

/* ---- EVENT VIEW ------------------------------------------------------------
 * Its calc, f_001E4C7C, keeps its state at [0x0043E0D0]: + 8 what it's
 * doing (1 the menu, 2 and 3 loading and running an event, 0x58 the flag
 * editor), + 0x10 the row picked (0 to 5, Up/Down), and the rows' values:
 *   0  + 0x14  the event, 0 to 999 (Left/Right by 1, L/R by 10): A loads
 *              event/eNNN/eNNN.bf and .mbm and runs it;
 *   1  + 0x18  the procedure of its script that A runs;
 *   2          A opens the flag editor, f_002D85A4;
 *   3  + 0x20  load from the PC: while it runs, the loader (f_002AE6C8)
 *              doesn't put "rom:/" before file names (0x00465040);
 *   4  + 0x23  start on black: both screens faded out first (f_00282E6C);
 *   5  + 0x24  set the event's flag once it's over (f_002899C4).
 * Start leaves. Its draw tasks, "EVENT VIEW UDRAW" and "DDRAW", are given
 * f_0020F55C and f_002CA028, both a bare "return 0" (the linker made one
 * of each for the whole game), made children of the calc task, [view +
 * 0]: the hook at f_0020F55C draws when its task is that one's child, on
 * the top screen. The flag editor (f_002D85A4) moves over the game's 2048
 * flags at 0x0043E360, by 1 (Left/Right), 16 (Up/Down) and 256 (L/R); A
 * switches one, B goes back. It still reads the 256 of the page it's on
 * each frame, the remains of its drawing. The flags are bits from
 * [0x0043E2A8 + 4] + 0xB9A4, flag n bit n & 7 of byte n >> 3. */

#define EVENT_VIEW 0x0043E0D0u
#define FLAG_CURSOR 0x0043E360u
#define GAME_STATE 0x0043E2A8u
#define FLAGS 0xB9A4u
#define FLAG_COUNT 0x800u

static const char *on_off(uint8_t value) {
    return value ? "ON" : "OFF";
}

static int flag_editor(Prog *p) {
    Context *ctx = p->ctx;
    int32_t cursor = (int32_t)mem_read32(ctx, FLAG_CURSOR);
    uint32_t state = mem_read32(ctx, GAME_STATE + 4);
    if (cursor < 0 || cursor >= (int32_t)FLAG_COUNT || !state)
        return 0;
    uint32_t page = (uint32_t)cursor & ~0xFFu;
    int pick_row = (cursor & 0xFF) >> 4, pick_col = cursor & 0xF;
    uint32_t flags = state + FLAGS;
    const float x = 4, y = 1, w = 300;
    if (box(p, x, y, w, 17, -1)) return 1;
    /* the picked flag, behind its digit: "XXX  " then 16 digits in fours */
    float col_x = x + INSET + CHAR_W * (5 + pick_col + pick_col / 4);
    if (rect(p, PICK, col_x - 1, row_y(y, pick_row) + 1, CHAR_W + 1, ROW)) return 1;
    if (title(p, x, y, "Flags   A switch  L/R page  B back")) return 1;
    for (int row = 0; row < 16; row++) {
        uint32_t first = page + 16u * row;
        uint8_t lo = mem_read8(ctx, flags + (first >> 3));
        uint8_t hi = mem_read8(ctx, flags + (first >> 3) + 1);
        char bits[20];
        int at = 0;
        for (int i = 0; i < 16; i++) {
            uint8_t byte = i < 8 ? lo : hi;
            bits[at++] = (byte >> (i & 7)) & 1 ? '1' : '.';
            if (i % 4 == 3 && i < 15)
                bits[at++] = ' ';
        }
        bits[at] = 0;
        if (textf(p, x + INSET, row_y(y, row), "%03X  %s", first, bits)) return 1;
    }
    if (textf(p, x + INSET, row_y(y, 16), "Flag %03X (%d): %s", cursor, cursor,
              on_off(mem_read8(ctx, flags + (cursor >> 3)) >> (cursor & 7) & 1))) return 1;
    return 0;
}

static int event_view(Prog *p) {
    Context *ctx = p->ctx;
    uint32_t view = mem_read32(ctx, EVENT_VIEW);
    /* f_0020F55C runs for others too: only EVENT VIEW's draw task, a
       child of its calc task */
    if (!view || task_parent(ctx, p->arg) != mem_read32(ctx, view))
        return 0;
    if (bind_screen(p)) return 1;
    uint32_t doing = mem_read32(ctx, view + 8);
    if (doing == 0x58)
        return flag_editor(p);
    if (doing != 1)
        return 0;
    int row = (int)mem_read32(ctx, view + 0x10);
    uint32_t event = mem_read32(ctx, view + 0x14);
    const float x = 8, y = 6, w = 232;
    if (box(p, x, y, w, 8, row >= 0 && row < 6 ? row : -1)) return 1;
    if (title(p, x, y, "Event View")) return 1;
    if (textf(p, x + INSET, row_y(y, 0), "Event      %03u e%03u.bf", event, event)) return 1;
    if (textf(p, x + INSET, row_y(y, 1), "Procedure  %u", mem_read32(ctx, view + 0x18))) return 1;
    if (textf(p, x + INSET, row_y(y, 2), "Flags...")) return 1;
    if (textf(p, x + INSET, row_y(y, 3), "Load from PC   %s", on_off(mem_read8(ctx, view + 0x20)))) return 1;
    if (textf(p, x + INSET, row_y(y, 4), "Start black    %s", on_off(mem_read8(ctx, view + 0x23)))) return 1;
    if (textf(p, x + INSET, row_y(y, 5), "Set its flag   %s", on_off(mem_read8(ctx, view + 0x24)))) return 1;
    if (textf(p, x + INSET, row_y(y, 7), "A run  START leave")) return 1;
    return 0;
}

static Site event_view_site = { .entry = 0x0020F55Cu };

int smt4_draw_event_view(Context *ctx) {
    return run(ctx, &event_view_site, event_view);
}

/* ---- SOUND TEST -------------------------------------------------------------
 * Its calc, f_001E9518, keeps its state at [0x0044E110]: + 8 what it's
 * doing (1 the test), + 0x10 the test picked, 0 to 9 (Left/Right); A runs
 * it, Start leaves. Each test is one call, with these arguments. Its draw
 * task, "ST D" on the bottom screen, is f_002CA6A4, whose call was taken
 * out (a nop is left), a child of the calc task, [test + 0]. */

#define SOUND_TEST 0x0044E110u

static const char *const sound_tests[10] = {
    "f_00287590(0x1000010)",
    "f_0029117C(0x1E)",
    "f_002A0640(0x1000004, 0, 60)",
    "f_002A0640(0x1000007, 0, 60)",
    "f_0029C650(0xF)",
    "f_0018AE60(0x1000009, 0, 60)",
    "f_0018AE60(0x1000006, 0, 60)",
    "f_00262BCC(0x1000010, 0xF)",
    "f_00262BCC(0x1000004, 0xF)",
    "f_00262BCC(0x1000009, 0xF)",
};

static int sound_test(Prog *p) {
    Context *ctx = p->ctx;
    uint32_t test = mem_read32(ctx, SOUND_TEST);
    if (!test || task_parent(ctx, p->arg) != mem_read32(ctx, test) || mem_read32(ctx, test + 8) != 1)
        return 0;
    uint32_t picked = mem_read32(ctx, test + 0x10);
    if (picked >= 10)
        return 0;
    const float x = 4, y = 6, w = 312;
    if (bind_screen(p)) return 1;
    if (box(p, x, y, w, 4, 0)) return 1;
    if (title(p, x, y, "Sound Test")) return 1;
    if (textf(p, x + INSET, row_y(y, 0), "< Test %u of 10 >", picked + 1)) return 1;
    if (textf(p, x + INSET, row_y(y, 1), "%s", sound_tests[picked])) return 1;
    if (textf(p, x + INSET, row_y(y, 3), "A run  START leave")) return 1;
    return 0;
}

static Site sound_test_site = { .entry = 0x002CA6A4u };

int smt4_draw_sound_test(Context *ctx) {
    return run(ctx, &sound_test_site, sound_test);
}

/* ---- EPL EDITOR --------------------------------------------------------------
 * The effect editor (AsdSDK's EffectEditor, sequence 2) is built on effMenu:
 * menus of {title, x, y, ..., items + 0x14, count + 0x18}, items of {label,
 * type, value's address, min, max, step}, drawn on the bottom screen.
 * f_001B1A88 draws a menu: for the title and each row it queues a box
 * (f_002829F0, into the command list that the bottom screen's draw,
 * f_002D7D1C, draws), formats the row with sprintf into a buffer on its
 * stack ("%-7s:%-d", "%-7s:%-4.1f", "%-7s:OPQ" and so on), and then prints
 * it with x, y and a colour from 0x004724C8 + 0xC: r0 x, r1 y, r2 the
 * colour, r3 the text. The print is what was taken out, its call left as a
 * "mov r0, r0" at each of the eight places it was made, at the two of
 * the file chooser's draw (f_002F8270, below), and at the four of the save
 * dialog's keyboard (f_002F2C30: the name, each key, BS and OK). Rows are 10 high (the
 * chooser's 12); the colour is 5 for a title, 4 for the row the cursor is
 * on, 2, 4, 5 and 6 for the labels of an RGBA value's channels (2 also for
 * a row whose min is -2), and 8 more when the row can't be changed (its
 * min -1). The colours themselves went with the print: these are ours.
 *
 * tools/build/src/patch.rs has each of those places call smt4_epl_print,
 * which keeps the line; f_00302458, which empties the command lists at the
 * start of each of the editor's frames (f_001DCB5C), calls smt4_epl_clear;
 * and the bottom screen's draw task, "effEditor2DDLCD" (f_002FCC94: bind
 * the screen, f_002D7D1C), draws the lines after the boxes, in its place:
 * the same two calls, then the lines, then it returns 0 as it would. */

#define EPL_FONTS 0x00464A70u
#define TEXT_FONT 0x002B2D6Cu
#define EPL_LIST_DRAW 0x002D7D1Cu
#define EPL_LINES 160
#define EPL_TEXT 48
/* the debug font is 13 high, the rows 10 */
#define EPL_SCALE 0.75f

typedef struct {
    int16_t x, y;
    uint8_t colour;
    char text[EPL_TEXT];
} EplLine;

static EplLine epl_lines[EPL_LINES];
static int epl_count;

/* effMenu's colours, as the rows use them: white, then the channels' red,
 * green and blue, green also the cursor's and blue the titles', and grey
 * for alpha; + 8 dimmed, for a row that can't be changed */
static const uint32_t epl_colours[8] = {
    0xFFFFFFFFu, 0xA0A0A0FFu, 0xFF6060FFu, 0xFFFF60FFu,
    0x60FF60FFu, 0x80C8FFFFu, 0xD0D0D0FFu, 0xFF80FFFFu,
};

static uint32_t epl_colour(uint8_t colour) {
    uint32_t rgba = epl_colours[colour & 7];
    if (colour & 8)
        rgba = (rgba >> 1 & 0x7F7F7F00u) | 0xFFu;
    return rgba;
}

void smt4_epl_clear(Context *ctx) {
    (void)ctx;
    epl_count = 0;
}

void smt4_epl_print(Context *ctx, uint32_t x, uint32_t y, uint32_t colour, uint32_t text) {
    if (epl_count >= EPL_LINES || !text)
        return;
    EplLine *line = &epl_lines[epl_count];
    int n = 0;
    for (; n < EPL_TEXT - 1; n++) {
        char c = (char)mem_read8(ctx, text + (uint32_t)n);
        if (!c)
            break;
        line->text[n] = c;
    }
    while (n > 0 && line->text[n - 1] == ' ')
        n--;
    if (!n)
        return;
    line->text[n] = 0;
    line->x = (int16_t)x;
    line->y = (int16_t)y;
    line->colour = (uint8_t)colour;
    epl_count++;
}

/* a line in the debug font, scaled: f_002AEFC8's call to the font's draw,
 * f_002B2D6C, with a scale (s3) of its own */
static int text_scaled(Prog *p, uint32_t rgba, float x, float y, float scale, const char *text) {
    if (p->n != p->step) {
        p->n++;
        return 0;
    }
    p->n++;
    Context *ctx = p->ctx;
    uint32_t at = p->scratch + 16;
    uint32_t length = 0;
    for (; length < LINE - 1 && text[length]; length++)
        mem_write8(ctx, at + length, (uint8_t)text[length]);
    mem_write8(ctx, at + length, 0);
    ctx->r[0] = rgba;
    ctx->r[1] = mem_read32(ctx, EPL_FONTS + 0xC);
    ctx->r[2] = at;
    ctx->r[3] = length;
    ctx->vfp[0] = float_bits(x);
    ctx->vfp[1] = float_bits(y);
    ctx->vfp[2] = float_bits(0.0f);
    ctx->vfp[3] = float_bits(scale);
    ctx->vfp[4] = float_bits(10.0f);
    ctx->vfp[5] = float_bits(13.0f);
    ctx->vfp[6] = float_bits(0.0f);
    ctx->vfp[7] = float_bits(1.0f);
    ctx->r[15] = TEXT_FONT;
    return 1;
}

static int epl_editor(Prog *p) {
    if (!epl_count)
        return 0;
    if (bind_screen(p)) return 1;
    if (call(p, EPL_LIST_DRAW)) return 1;
    if (reset_2d(p)) return 1;
    for (int i = 0; i < epl_count; i++) {
        const EplLine *line = &epl_lines[i];
        if (text_scaled(p, epl_colour(line->colour), line->x, line->y, EPL_SCALE, line->text)) return 1;
    }
    return 0;
}

static Site epl_editor_site = { .entry = 0x002FCC94u, .replace = 1 };

int smt4_draw_epl_editor(Context *ctx) {
    return run(ctx, &epl_editor_site, epl_editor);
}

/* ---- EPL EDITOR's file chooser -------------------------------------------------
 * LOAD(EPL) and LOAD PARTS ask f_00243234(folder, ..., result) for a file,
 * once a frame until it has one. It keeps a list of the folder's files at
 * 0x0044EA80 + 0x3C and a chooser made from it (f_0030ED58) at + 0x40; the
 * list came from the developers' PC, and the call that made it is gone (a
 * nop at 0x002432C4, with the list left 0), so the chooser was made again
 * each frame from nothing and the editor waited on it for good.
 *
 * The list, as the chooser (f_002F8270) and f_0024736C, which frees it,
 * read it: + 4 the folder ("%s%s" with a name makes the path), + 8 the
 * first file; a file has its kind at + 0 (0 a plain file; 1 and 2 have the
 * chooser show a picture or a model of it, 8 a folder), its name at + 0xC,
 * and the previous and next files at + 0x3C and + 0x40. Each is a block of
 * the game's heap (f_002C34A4), which the game frees (f_002C4360).
 *
 * So the entry of f_00243234 makes one for "effect_editor/", when there's
 * none, of the effects there on the ROM, with blocks it asks f_002C34A4
 * for, and the nop's patch hands it over in the list's place. Up/Down
 * move, L/R by 18, A loads and B goes back. Any other folder (LOAD
 * PARTS' "effect_editor/ep/", which the ROM doesn't have) is answered
 * "cancelled" at once. */

#define EPL_EDITOR 0x0044EA80u
#define ALLOC 0x002C34A4u
#define EPL_FOLDER "effect_editor/"
#define FILE_SIZE 0x48u
#define FILE_NAME 0x0Cu
#define FILE_NAME_SIZE 0x30u
#define FILE_PREV 0x3Cu
#define FILE_NEXT 0x40u

/* the effects in effect_editor/ on the ROM (the battles load some of them,
 * effect_editor/%s.EPL); there's no listing a folder from here */
static const char *const epl_files[] = {
    "009.EPL", "016.EPL", "A0.EPL", "A2.EPL", "ABC.EPL", "ARROW.EPL", "AT-003.EPL",
    "CMY02_01.EPL", "EM03.EPL", "F_EFT01.EPL", "F_EFT02.EPL", "F_EFT03.EPL",
    "F_EFT04.EPL", "F_EFT05.EPL", "F_EFT06.EPL", "F_EFT07.EPL", "FLASH01.EPL",
    "FLASH02.EPL", "FLASH03.EPL", "FLASH04.EPL", "FLASH05_03.EPL", "M00_HA00B.EPL",
    "M00_HA00W.EPL", "M00_HA01B.EPL", "M00_SM00L.EPL", "M00_SM00S.EPL",
    "M00_SM03S.EPL", "M00_SM06S.EPL", "M00_SM09S.EPL", "M00_SM12S.EPL",
    "M01_SM03M.EPL", "M01_SM03S.EPL", "M01_SM06M.EPL", "M01_SM06S.EPL",
    "M01_SM09M.EPL", "M01_SM12M.EPL", "M02_SM00M.EPL", "M03_SM12L.EPL",
    "M04_SM00S.EPL", "M05_FL00S.EPL", "M06_HA00W.EPL", "M07_HA00B.EPL", "MAT002.EPL",
    "TAIM.EPL", "TEST.EPL", "TV_EFF.EPL", "ueda_test001.EPL",
};
#define EPL_FILES (int)(sizeof epl_files / sizeof epl_files[0])

/* a list made, not handed over yet */
static uint32_t epl_list;

/* a block of `size` bytes of the game's heap, as the effect editor asks for
 * its own: f_002C34A4(0x10000, 0x100, 0, size, 0x10, 1) */
static int alloc(Prog *p, uint32_t size) {
    if (!turn(p))
        return 0;
    Context *ctx = p->ctx;
    ctx->r[0] = 0x10000;
    ctx->r[1] = 0x100;
    ctx->r[2] = 0;
    ctx->r[3] = size;
    mem_write32(ctx, p->scratch, 0x10);
    mem_write32(ctx, p->scratch + 4, 1);
    ctx->r[15] = ALLOC;
    return 1;
}

static void write_string(Context *ctx, uint32_t at, const char *text, uint32_t size) {
    uint32_t i = 0;
    for (; i + 1 < size && text[i]; i++)
        mem_write8(ctx, at + i, (uint8_t)text[i]);
    mem_write8(ctx, at + i, 0);
}

static int is_epl_folder(Context *ctx, uint32_t folder) {
    const char *want = EPL_FOLDER;
    for (uint32_t i = 0;; i++) {
        uint8_t c = mem_read8(ctx, folder + i);
        if (c != (uint8_t)want[i])
            return 0;
        if (!c)
            return 1;
    }
}

static int epl_file_list(Prog *p) {
    Context *ctx = p->ctx;
    if (epl_list || mem_read32(ctx, EPL_EDITOR + 0x3C) || !p->arg || !is_epl_folder(ctx, p->arg))
        return 0;
    const int files = EPL_FILES;
    /* the list, its folder, then the files */
    static uint32_t got[2 + EPL_FILES];
    int blocks = 2 + files;
    if (p->step >= 1 && p->step <= (uint32_t)blocks)
        got[p->step - 1] = p->last;
    if (alloc(p, 0x10)) return 1;
    if (alloc(p, 0x40)) return 1;
    for (int i = 0; i < files; i++)
        if (alloc(p, FILE_SIZE)) return 1;
    for (int i = 0; i < blocks; i++)
        if (!got[i])
            return 0;
    uint32_t list = got[0], folder = got[1];
    write_string(ctx, folder, EPL_FOLDER, 0x40);
    for (int i = 0; i < files; i++) {
        uint32_t file = got[2 + i];
        for (uint32_t at = 0; at < FILE_SIZE; at += 4)
            mem_write32(ctx, file + at, 0);
        write_string(ctx, file + FILE_NAME, epl_files[i], FILE_NAME_SIZE);
        mem_write32(ctx, file + FILE_PREV, i ? got[1 + i] : 0);
        mem_write32(ctx, file + FILE_NEXT, i + 1 < files ? got[3 + i] : 0);
    }
    mem_write32(ctx, list + 0, (uint32_t)files);
    mem_write32(ctx, list + 4, folder);
    mem_write32(ctx, list + 8, got[2]);
    mem_write32(ctx, list + 0xC, 0);
    epl_list = list;
    return 0;
}

static Site epl_files_site = { .entry = 0x00243234u };

int smt4_epl_files(Context *ctx) {
    Site *site = &epl_files_site;
    /* another folder (LOAD PARTS'), when it's asked anew: nothing to
       choose, so the answer is "cancelled" (+ 0x100 of the result, 2), as
       B would give. An empty chooser would read its no file's + 4 */
    if (!site->running && ctx->r[0] && !epl_list && !mem_read32(ctx, EPL_EDITOR + 0x3C)
        && !is_epl_folder(ctx, ctx->r[0])) {
        mem_write32(ctx, ctx->r[2] + 0x100, 2);
        ctx->r[15] = ctx->r[14] & ~1u;
        ctx->thumb = ctx->r[14] & 1u;
        ctx->exit = EXIT_UNWIND;
        return 1;
    }
    return run(ctx, site, epl_file_list);
}

/* at 0x002432C8, where the list is made into a chooser: the list made at
 * the entry, kept at + 0x3C as the game kept its own */
uint32_t smt4_epl_file_list(Context *ctx, uint32_t editor) {
    uint32_t list = epl_list;
    if (!list)
        return 0;
    epl_list = 0;
    mem_write32(ctx, editor + 0x3C, list);
    return list;
}

/* ---- after the budget check ---------------------------------------------------
 * at each function that goes on after its drawing, once it does */
void smt4_debug_draw_ran(Context *ctx, uint32_t entry) {
    (void)ctx;
    Site *const sites[] = { &start_menu_site, &event_view_site, &sound_test_site, &epl_files_site };
    for (size_t i = 0; i < sizeof sites / sizeof sites[0]; i++)
        if (sites[i]->entry == entry)
            sites[i]->done = 0;
}
