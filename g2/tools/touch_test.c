/* touch_test.c - checks g2/naco/touch_g2.h on made-up touches (runs on the Mac). License: MIT. */
#include <stdio.h>
#include "../naco/touch_g2.h"
static tg_t g; static int got[8], ng, bad; static long T;
static void f(int t, int c, int v) { int e = tg_feed(&g, t, c, v, T); if (e) got[ng++] = e; }
static void put(int s, int id, int x, int y) { f(EV_ABS, ABS_MT_SLOT, s); f(EV_ABS, ABS_MT_TRACKING_ID, id); if (id >= 0) { f(EV_ABS, ABS_MT_POSITION_X, x); f(EV_ABS, ABS_MT_POSITION_Y, y); } }
static void syn(void) { f(EV_SYN, SYN_REPORT, 0); }
static void wait_(long ms) { for (long i = 0; i < ms; i += 50) { T += 50000; int e = tg_tick(&g, T); if (e) got[ng++] = e; } }
static void want(const char *n, int a, int b) { int ok = ng == (a ? b ? 2 : 1 : 0) && (!a || got[0] == a) && (!b || got[1] == b); printf("%s %s\n", ok ? "ok  " : "FAIL", n); if (!ok) { bad++; for (int i = 0; i < ng; i++) printf("   got %d\n", got[i]); } ng = 0; T += 1000000; }
static void drag(int x1, int y1, int x2, int y2, int k) { put(0, 5, x1, y1); syn(); for (int i = 1; i <= k; i++) { T += 15000; put(0, 5, x1 + (x2 - x1) * i / k, y1 + (y2 - y1) * i / k); syn(); } put(0, -1, 0, 0); syn(); }
int main(void)
{
    tg_init(&g); T = 1000000;
    put(0, 1, 600, 600); syn(); wait_(100); put(0, -1, 0, 0); syn(); want("tap", TG_TAP, 0);
    put(0, 2, 600, 600); syn(); wait_(3500); put(0, -1, 0, 0); syn(); want("hold 3 s, no events meanwhile: once", TG_HOLD, 0);
    put(0, 3, 600, 600); syn(); wait_(2800); put(0, -1, 0, 0); syn(); want("held 2.8 s: nothing", 0, 0);
    put(0, 3, 600, 600); syn(); for (int i = 0; i < 80; i++) { T += 50000; put(0, 3, 600 + i % 7 * 10, 600 - i % 5 * 10); syn(); } put(0, -1, 0, 0); syn(); want("hold with a wandering finger", TG_HOLD, 0);
    put(0, 3, 600, 600); syn(); wait_(1000); put(0, 3, 720, 600); syn(); wait_(4000); put(0, -1, 0, 0); syn(); want("moved during the hold: nothing", 0, 0);
    drag(300, 600, 900, 620, 10); want("swipe x+", TG_XP, 0); drag(900, 600, 300, 620, 10); want("swipe x-", TG_XM, 0);
    drag(600, 300, 650, 900, 10); want("swipe y+", TG_YP, 0); drag(600, 900, 650, 300, 10); want("swipe y-", TG_YM, 0);
    drag(600, 600, 750, 600, 5); want("short drag: nothing", 0, 0);
    put(0, 5, 600, 600); syn(); T += 20000; put(1, 6, 800, 600); syn(); wait_(100); put(0, -1, 0, 0); syn(); T += 10000; put(1, -1, 0, 0); syn(); want("two-finger tap", TG_TAP2, 0);
    put(0, 5, 600, 600); put(1, 6, 800, 600); syn(); wait_(4000); put(0, -1, 0, 0); put(1, -1, 0, 0); syn(); want("two-finger hold (DJI's lock): nothing", 0, 0);
    put(0, 5, 600, 600); syn(); wait_(1000); put(1, 6, 800, 600); syn(); wait_(200); put(1, -1, 0, 0); syn(); wait_(4000); put(0, -1, 0, 0); syn(); want("second finger during a hold: nothing", 0, 0);
    put(0, 5, 600, 600); syn(); f(EV_SYN, SYN_DROPPED, 0); wait_(4000); put(0, 5, 610, 600); syn(); put(0, -1, 0, 0); syn(); ng = 0; put(0, 7, 600, 600); syn(); wait_(100); put(0, -1, 0, 0); syn(); want("works again after lost events", TG_TAP, 0);
    printf("%s\n", bad ? "FAILED" : "all ok"); return bad;
}
