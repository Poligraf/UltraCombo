/* The button map, the Start filter, the shortcuts and the picture's place, as pure functions. gcc -I.. -I../../../src */
#include <stdio.h>
#include <string.h>
#include "../pandory_input.h"
#include "../pandory_scale.h"
#include "../pandory_ring.h"
static int bad;
#define CHECK(c, ...) do { if (!(c)) { ++bad; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

int main(void) {
    /* every bit of both players has a key, and no key two meanings */
    unsigned seen[2] = { 0, 0 };
    for (int sc = 0; sc < 512; ++sc) { int p = 9; unsigned b = in_map(sc, &p); if (b) { CHECK(p < 2 && !(b & (b - 1)), "key %d", sc); seen[p] |= b; } }
    CHECK(seen[0] == 0xfff && seen[1] == 0xfff, "buttons without a key: %x %x", seen[0], seen[1]);

    for (int p = 0; p < 2; ++p) for (int len = 1; len <= 60; ++len) { /* a press of any length: one coin, then one Start */
        input_t in; memset(&in, 0, sizeof in);
        int coins = 0, starts = 0, first_coin = -1, first_start = -1, c = 0, s = 0;
        for (int f = 0; f < 120; ++f) {
            unsigned h[2] = { 0, 0 }; uint32_t o[2];
            if (f < len) h[p] = START;
            CHECK(input_step(&in, h, o) == ACT_NONE, "an action by Start alone");
            CHECK((o[p] & (START | SELECT)) != (START | SELECT), "coin and Start together");
            CHECK(!o[!p], "the other player");
            if ((o[p] & SELECT) && !c) { ++coins; first_coin = f; }
            if ((o[p] & START) && !s) { ++starts; first_start = f; }
            c = !!(o[p] & SELECT); s = !!(o[p] & START);
        }
        CHECK(coins == 1 && starts == 1 && first_coin == ST_HOLDBACK && first_start > first_coin, "length %d: %d coins %d starts", len, coins, starts);
    }
    for (int gap = 0; gap <= 5; ++gap) for (int who = 0; who < 2; ++who) { /* 1+2: the menu, once, and nothing for the game */
        input_t in; memset(&in, 0, sizeof in);
        int menus = 0;
        for (int f = 0; f < 80; ++f) {
            unsigned h[2] = { 0, 0 }; uint32_t o[2];
            if (f < 40) h[who] = START;
            if (f >= gap && f < 30) h[!who] = START;
            menus += input_step(&in, h, o) == ACT_MENU;
            CHECK(!o[0] && !o[1], "gap %d: the game saw the chord at %d", gap, f);
        }
        CHECK(menus == 1, "gap %d: %d menus", gap, menus);
    }
    static const struct { int bit, act; } hot[] = { { BTN_HQ, ACT_SAVE }, { BTN_HM, ACT_LOAD }, { BTN_LQ, ACT_QUIT }, { BTN_HF, ACT_NONE }, { BTN_LM, ACT_NONE }, { BTN_LF, ACT_NONE } };
    for (int p = 0; p < 2; ++p) for (unsigned i = 0; i < 6; ++i) for (int early = 0; early < 2; ++early) {
        input_t in; memset(&in, 0, sizeof in);
        int got = ACT_NONE, n = 0, passed = 0;
        for (int f = 0; f < 80; ++f) {
            unsigned h[2] = { 0, 0 }; uint32_t o[2];
            if (f < 60) h[p] = START;
            if (f >= (early ? 5 : 20) && f < 40) h[p] |= 1u << hot[i].bit;
            int a = input_step(&in, h, o);
            if (a) { got = a; ++n; }
            passed |= !!(o[p] & 1u << hot[i].bit);
        }
        int want = early ? ACT_NONE : hot[i].act;
        CHECK(got == want && n == (want != ACT_NONE), "Start + bit %d early %d: action %d x%d", hot[i].bit, early, got, n);
        CHECK(passed == (want == ACT_NONE), "Start + bit %d: the game saw it: %d", hot[i].bit, passed);
    }
    for (int v = -32768; v <= 32767; ++v) { /* louder, in order, the same both ways, and never past the end */
        int o = volume_apply(v, VOLUME_DEFAULT), w = v * 8 / 5;
        CHECK(o == (w > 32767 ? 32767 : w < -32768 ? -32768 : w), "volume of %d: %d", v, o);
        CHECK(volume_apply(v, 100) == v && !volume_apply(v, 0), "volume 100 or 0 of %d", v);
    }
    CHECK(volume_apply(11784, VOLUME_DEFAULT) == 18854, "the games' loudest sample");
    CHECK(volume_from(NULL) == 160 && volume_from("") == 160 && volume_from("100") == 100 && volume_from("0") == 0 && volume_from("400") == 400, "volume switch");
    CHECK(volume_from("401") == 160 && volume_from("-5") == 160 && volume_from("loud") == 160 && volume_from("99999999999") == 160, "bad volume switch");
    { /* after the menu, what is still held is dead until let go */
        input_t in; memset(&in, 0, sizeof in);
        unsigned h[2] = { START | 1, 0 }; uint32_t o[2];
        input_resume(&in, h);
        for (int f = 0; f < 50; ++f) { CHECK(!input_step(&in, h, o) && !o[0], "held over from the menu"); }
        h[0] = 0; input_step(&in, h, o); h[0] = 1; input_step(&in, h, o);
        CHECK(o[0] == 1, "works again");
    }
    static const struct { int mode, w, h, pw, ph, n; } sc[] = {
        { SCALE_AUTO, 640, 480, 640, 480, 2 }, { SCALE_AUTO, 1280, 720, 960, 720, 3 }, { SCALE_AUTO, 1024, 600, 640, 480, 2 },
        { SCALE_AUTO, 336, 240, 320, 240, 1 }, { SCALE_AUTO, 384, 224, 298, 224, 0 }, { SCALE_FIT, 1024, 600, 800, 600, 0 },
        { SCALE_STRETCH, 1280, 720, 1280, 720, 0 }, { SCALE_FIT, 640, 480, 640, 480, 2 }, { SCALE_INTEGER, 1024, 600, 640, 480, 2 } };
    for (unsigned i = 0; i < sizeof sc / sizeof *sc; ++i) {
        place_t p = scale_place(sc[i].mode, sc[i].w, sc[i].h, 320, 240);
        CHECK(p.w == sc[i].pw && p.h == sc[i].ph && p.n == sc[i].n && p.x == (sc[i].w - p.w) / 2 && p.y == (sc[i].h - p.h) / 2,
            "%dx%d mode %d: %dx%d n %d", sc[i].w, sc[i].h, sc[i].mode, p.w, p.h, p.n);
    }
    puts(bad ? "unit tests: FAILED" : "unit tests: ALL PASS");
    return bad != 0;
}
