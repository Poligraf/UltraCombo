/* Where the 320x240 picture goes on the screen; pure (tests/unit_test.c). The GPU does the scaling. */
#ifndef PANDORY_SCALE_H
#define PANDORY_SCALE_H
#include "config.h"
typedef struct { int x, y, w, h, n; } place_t; /* n: whole factor, 0: not a whole one */

static inline place_t scale_place(int mode, int sw, int sh, int w, int h) {
    place_t p = { 0, 0, sw, sh, 0 };
    int n = sw / w < sh / h ? sw / w : sh / h;
    if (mode == SCALE_AUTO) mode = n >= 1 && n * h * 10 >= sh * 6 ? SCALE_INTEGER : SCALE_FIT;
    if (mode == SCALE_INTEGER && n < 1) mode = SCALE_FIT;
    if (mode == SCALE_INTEGER) { p.w = w * n; p.h = h * n; p.n = n; }
    else {
        if (mode == SCALE_FIT) {
            if (sh * w / h <= sw) p.w = sh * w / h;
            else p.h = sw * h / w;
        }
        if (p.w % w == 0 && p.h % h == 0 && p.w / w == p.h / h) p.n = p.w / w; /* comes out whole anyway */
    }
    p.x = (sw - p.w) / 2;
    p.y = (sh - p.h) / 2;
    return p;
}
#endif
