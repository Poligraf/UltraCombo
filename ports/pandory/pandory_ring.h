/* Stereo samples from the sound thread to SDL's callback, and the pace of the emulation, which follows how many are
   waiting. Pure (tests/input_test.c). */
#ifndef PANDORY_RING_H
#define PANDORY_RING_H
#include <stdint.h>
#include <string.h>
#define RING_FRAMES 8192
typedef struct {
    int16_t buf[RING_FRAMES * 2];
    uint32_t w, r;          /* frames */
    uint32_t underruns, dropped;
    int16_t last[2];
    uint32_t refill;        /* after running dry, wait for this many: one short gap, not seconds of crackle */
    int dry;
} ring_t;

static inline uint32_t ring_fill(ring_t *q) {
    return __atomic_load_n(&q->w, __ATOMIC_ACQUIRE) - __atomic_load_n(&q->r, __ATOMIC_ACQUIRE);
}
static inline void ring_push(ring_t *q, const int16_t *s, uint32_t n) {
    uint32_t w = q->w, room = RING_FRAMES - (w - __atomic_load_n(&q->r, __ATOMIC_ACQUIRE));
    if (n > room) {
        q->dropped += n - room;
        n = room;
    }
    for (uint32_t i = 0; i < n; ++i, ++w) {
        q->buf[(w % RING_FRAMES) * 2] = s ? s[i * 2] : 0;
        q->buf[(w % RING_FRAMES) * 2 + 1] = s ? s[i * 2 + 1] : 0;
    }
    __atomic_store_n(&q->w, w, __ATOMIC_RELEASE);
}
static inline void ring_pull(ring_t *q, int16_t *out, uint32_t n, int quiet) {
    uint32_t r = q->r, have = __atomic_load_n(&q->w, __ATOMIC_ACQUIRE) - r, k, i;
    if (q->dry && have < q->refill)
        have = 0;
    k = have < n ? have : n;
    for (i = 0; i < k; ++i, ++r) {
        out[i * 2] = q->last[0] = q->buf[(r % RING_FRAMES) * 2];
        out[i * 2 + 1] = q->last[1] = q->buf[(r % RING_FRAMES) * 2 + 1];
    }
    if (k < n && !quiet && !q->dry)
        __atomic_fetch_add(&q->underruns, 1, __ATOMIC_RELAXED);
    q->dry = k < n;
    for (; i < n; ++i) { /* Nothing left: fade out instead of a click */
        out[i * 2] = q->last[0] = q->last[0] * 63 / 64;
        out[i * 2 + 1] = q->last[1] = q->last[1] * 63 / 64;
    }
    __atomic_store_n(&q->r, r, __ATOMIC_RELEASE);
}
/* The games are mixed quietly (the loudest sample of 24 stages: 11784 of 32767): percent = 160 is +4 dB. Never wraps. */
#define VOLUME_DEFAULT 160
#define VOLUME_MOST 400
static inline int volume_apply(int v, int percent) {
    v = v * percent / 100;
    return v > 32767 ? 32767 : v < -32768 ? -32768 : v;
}
static inline int volume_from(const char *s) { /* ULTRACOMBO_VOLUME: 0 to 400, anything else is the default */
    int v = 0;
    if (!s || !*s) return VOLUME_DEFAULT;
    for (; *s; ++s) {
        if (*s < '0' || *s > '9') return VOLUME_DEFAULT;
        if ((v = v * 10 + *s - '0') > VOLUME_MOST) return VOLUME_DEFAULT;
    }
    return v;
}
/* The length of the next frame: up to 0.5% longer when more than "target" wait, shorter when fewer */
static inline double pace_period(double period, double avgfill, double target) {
    double d = (avgfill - target) / target;
    if (d > 1) d = 1;
    if (d < -1) d = -1;
    return period * (1 + 0.005 * d);
}
#endif
