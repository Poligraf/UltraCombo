/* The cabinet's buttons, as pure functions (tests/unit_test.c). A key is looked up when it goes down and when it goes
   up, always with the same result, so nothing can stick when the menu opens or closes in between. */
#ifndef PANDORY_INPUT_H
#define PANDORY_INPUT_H
#include <stdint.h>
#include "config.h" /* BTN_*: the bit order of the game's input ports */

#define B(n) (1u << BTN_##n)
enum { START = 1 << BTN_START, SELECT = 1 << BTN_COIN };

/* SDL scancode -> player (0, 1) and bit; 0 for a key without a use */
static inline unsigned in_map(int scancode, int *player) {
    static const struct { uint8_t sc, pl; uint16_t bit; } map[] = {
        { 82, 0, B(UP) }, { 81, 0, B(DOWN) }, { 80, 0, B(LEFT) }, { 79, 0, B(RIGHT) }, /* arrows */
        { 4, 0, B(HQ) }, { 5, 0, B(HM) }, { 6, 0, B(HF) },                             /* A B C: punches */
        { 7, 0, B(LQ) }, { 8, 0, B(LM) }, { 9, 0, B(LF) },                             /* D E F: kicks */
        { 30, 0, START }, { 12, 0, SELECT }, { 34, 0, SELECT },                        /* 1, I, 5 */
        { 75, 1, B(UP) }, { 78, 1, B(DOWN) }, { 74, 1, B(LEFT) }, { 77, 1, B(RIGHT) }, /* PageUp PageDown Home End */
        { 14, 1, B(HQ) }, { 15, 1, B(HM) }, { 16, 1, B(HF) },                          /* K L M */
        { 17, 1, B(LQ) }, { 18, 1, B(LM) }, { 19, 1, B(LF) },                          /* N O P */
        { 31, 1, START }, { 38, 1, SELECT }, { 35, 1, SELECT },                        /* 2, 9, 6 */
    };
    for (unsigned i = 0; i < sizeof map / sizeof map[0]; ++i)
        if (map[i].sc == scancode) { *player = map[i].pl; return map[i].bit; }
    return 0;
}

/* Start is also a coin: a cabinet may have no coin button. A press is held back a moment, so that the first key of
   1+2 does nothing in the game; then comes a coin and, once the game has counted it, Start. */
#define ST_HOLDBACK 6
#define ST_COIN     6
#define ST_GAP      6
#define ST_START_AT (ST_HOLDBACK + ST_COIN + ST_GAP)
#define ST_PULSE    6   /* the shortest Start the game sees */
#define HOT_HOLD    15  /* Start must have been held this long for Start + button to be a shortcut */

typedef struct { int age, was, blocked; } start_t;  /* age: frames since the press + 1; 0: idle */

static inline unsigned start_step(start_t *s, int down) { /* bit 0: coin, bit 1: Start */
    int pressed = down && !s->was, a;
    unsigned out = 0;
    s->was = down;
    if (s->blocked) { s->blocked = down; return 0; }
    if (!s->age) {
        if (!pressed) return 0;
        s->age = 1;
    }
    a = s->age++ - 1;
    if (a >= ST_HOLDBACK && a < ST_HOLDBACK + ST_COIN) out = 1;
    if (a >= ST_START_AT) {
        if (down || a < ST_START_AT + ST_PULSE) out = 2;
        else s->age = 0;
    }
    return out;
}
static inline void start_cancel(start_t *s) { s->age = 0; s->blocked = 1; }

enum { ACT_NONE, ACT_MENU, ACT_SAVE, ACT_LOAD, ACT_QUIT };

typedef struct {
    start_t st[2];
    unsigned prev[2], ignore[2];
    int held[2];    /* frames Start has been held */
    int latched;    /* a chord was made: Start does nothing until both are up */
} input_t;

/* One frame: what is held now -> the game's two ports (pressed: 1), and what the port itself has to do.
   1+2, or Start and Select of one player: the menu. Start held, then button 1, 2 or 4: save, load, quit. */
static inline int input_step(input_t *in, const unsigned held[2], uint32_t out[2]) {
    int action = ACT_NONE;
    unsigned raw[2];
    for (int p = 0; p < 2; ++p) {
        in->ignore[p] &= held[p];
        raw[p] = held[p] & ~in->ignore[p];
        in->held[p] = (held[p] & START) ? in->held[p] + 1 : 0;
    }
    if (in->latched && !((held[0] | held[1]) & START)) in->latched = 0;
    if (!in->latched && ((held[0] & held[1] & START) || (raw[0] & (START | SELECT)) == (START | SELECT) ||
        (raw[1] & (START | SELECT)) == (START | SELECT))) {
        in->latched = 1;
        action = ACT_MENU;
    }
    for (int p = 0; p < 2; ++p) {
        const unsigned hot = B(HQ) | B(HM) | B(LQ);
        unsigned edge = raw[p] & ~in->prev[p] & hot;
        if (!in->latched && in->held[p] > HOT_HOLD && edge) {
            action = (edge & B(LQ)) ? ACT_QUIT : (edge & B(HQ)) ? ACT_SAVE : ACT_LOAD;
            in->ignore[p] |= edge;
            start_cancel(&in->st[p]);
        }
        in->prev[p] = raw[p];
        raw[p] &= ~in->ignore[p];
        if (in->latched) start_cancel(&in->st[p]);
        unsigned s = start_step(&in->st[p], !!(held[p] & START));
        out[p] = raw[p] & ~(unsigned)START;
        if (in->latched) out[p] &= ~(unsigned)SELECT;
        if (s & 1) out[p] |= SELECT;
        if (s & 2) out[p] |= START;
    }
    return action;
}

/* The game goes on after the menu: what is still held does nothing until it is let go */
static inline void input_resume(input_t *in, const unsigned held[2]) {
    for (int p = 0; p < 2; ++p) {
        in->ignore[p] = held[p];
        in->prev[p] = 0;
        in->held[p] = 0;
        start_cancel(&in->st[p]);
    }
    in->latched = 1;
}
#undef B
#endif
