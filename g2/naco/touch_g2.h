/* touch_g2.h - gestures from the Goggles 2 touchpad (/dev/input/event7 "cyttsp5_mt", slots 0..31, x and y 0..1319). Pure logic, no I/O.
 *   tap        one finger, short, still            two-finger tap   both short and still
 *   swipe      one finger, moved TG_SWIPE or more (reported once, when it has moved that far)
 *   hold       one finger still for TG_HOLD_US (reported while the finger is still down; needs tg_tick)
 * A touch that ever had two fingers can only be a two-finger tap; DJI's own two-finger hold (lock) gives nothing.
 * After a hold or a swipe the rest of that touch is ignored. License: MIT. */
#ifndef TOUCH_G2_H
#define TOUCH_G2_H
#include <linux/input-event-codes.h>
#include <string.h>
#define TG_SLOTS 32
#define TG_HOLD_US 3000000L
#define TG_TAP_US 400000L
#define TG_STILL 90            /* a still finger wanders less than this (of 1320) */
#define TG_SWIPE 200
enum { TG_NONE, TG_TAP, TG_TAP2, TG_XM, TG_XP, TG_YM, TG_YP, TG_HOLD };   /* XM: x got smaller ... */
typedef struct { int slot, id[TG_SLOTS], x[TG_SLOTS], y[TG_SLOTS], n, most, used, x0, y0, first, still; long t0; } tg_t;

static void tg_init(tg_t *g) { memset(g, 0, sizeof *g); for (int i = 0; i < TG_SLOTS; i++) g->id[i] = -1; }
static int tg_far(const tg_t *g, int *dx, int *dy) { *dx = g->x[g->first] - g->x0; *dy = g->y[g->first] - g->y0; return (*dx < 0 ? -*dx : *dx) > (*dy < 0 ? -*dy : *dy) ? (*dx < 0 ? -*dx : *dx) : (*dy < 0 ? -*dy : *dy); }
/* the hold: call while a finger is down, also when no events come. now: the same clock as the events' times. */
static int tg_tick(tg_t *g, long now)
{
    if (!g->n || g->most != 1 || g->used || !g->still || now - g->t0 < TG_HOLD_US) return TG_NONE;
    g->used = 1; return TG_HOLD;
}
/* lost events (SYN_DROPPED): forget the touch; nothing is reported until all fingers were up again */
static int tg_feed(tg_t *g, int type, int code, int v, long t)
{
    if (type == EV_ABS) {
        if (code == ABS_MT_SLOT) { g->slot = v; return TG_NONE; }
        if (g->slot < 0 || g->slot >= TG_SLOTS) return TG_NONE;
        if (code == ABS_MT_TRACKING_ID) g->id[g->slot] = v;
        else if (code == ABS_MT_POSITION_X) g->x[g->slot] = v;
        else if (code == ABS_MT_POSITION_Y) g->y[g->slot] = v;
        return TG_NONE;
    }
    if (type != EV_SYN) return TG_NONE;
    if (code == SYN_DROPPED) { int s = g->slot; tg_init(g); g->slot = s; g->used = 1; return TG_NONE; }
    if (code != SYN_REPORT) return TG_NONE;
    int n = 0, f = -1; for (int i = 0; i < TG_SLOTS; i++) if (g->id[i] >= 0) { n++; if (f < 0) f = i; }
    int ev = TG_NONE, dx, dy;
    if (n && !g->n) { g->first = f; g->x0 = g->x[f]; g->y0 = g->y[f]; g->t0 = t; g->most = n; g->still = 1; g->used = 0; }
    else if (n) {
        if (n > g->most) g->most = n;
        if (g->id[g->first] >= 0) {
            int far = tg_far(g, &dx, &dy); if (far > TG_STILL) g->still = 0;
            if (g->most == 1 && !g->used && far >= TG_SWIPE) { g->used = 1; int h = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy); ev = h ? (dx < 0 ? TG_XM : TG_XP) : (dy < 0 ? TG_YM : TG_YP); }
        }
    } else if (g->n) {
        if (!g->used && g->still && t - g->t0 <= TG_TAP_US) ev = g->most == 1 ? TG_TAP : g->most == 2 ? TG_TAP2 : TG_NONE;
        g->most = 0; g->used = 0;
    }
    g->n = n;
    if (!ev) ev = tg_tick(g, t);
    return ev;
}
#endif
