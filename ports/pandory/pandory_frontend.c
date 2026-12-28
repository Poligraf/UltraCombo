/* UltraCombo on the Pandory DX: SDL 2.0.7 front end, in place of src/frontend.c, video.c, shaders.c and picker.c.
   Threads: this one (events, drawing, display), the game (emu_main), the sound board (dcs.c), SDL's audio callback. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <link.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <SDL.h>

#include "adjust.h"
#include "config.h"
#include "game.h"
#include "ide.h"
#include "machine.h"
#include "mem.h"
#include "osd.h"
#include "picker.h"
#include "rec.h"
#include "rec_build.h"
#include "sound.h"
#include "state.h"
#include "version.h"
#include "pandory_input.h"
#include "pandory_ring.h"
#include "pandory_scale.h"

#define PIC_W 320
#define PIC_H 240
#define RATE 48000
#define FILL 2300 /* samples kept waiting: 48 ms */
#ifndef SDL_PIXELFORMAT_XRGB8888
#define SDL_PIXELFORMAT_XRGB8888 SDL_PIXELFORMAT_RGB888
#endif

/* main.c's options for what this build does not have */
const char *opt_net_host, *opt_net_join;
bool opt_test_shaders;

static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}
static void sleep_until(double ms) {
    struct timespec t = { (time_t)(ms / 1e3), 0 };
    t.tv_nsec = (long)((ms - t.tv_sec * 1e3) * 1e6);
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL) == EINTR) { }
}
#include "pandory_vblank.h"

static int scale_env = -1, frameskip = 1, profile;
static unsigned ticks; /* passes of the main loop */

/* ---- display ---------------------------------------------------------------------------------------------------- */
static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static int out_w, out_h, tex_linear = -1;
static place_t place;
static double t_upload, t_present;
static uint32_t ov[PIC_W * PIC_H]; /* menu and messages, 0xAARRGGBB */

static void display_place(void) {
    place = scale_place(scale_env >= 0 ? scale_env : cfg.scale_mode, out_w, out_h, PIC_W, PIC_H);
    int linear = !place.n;
    if (linear != tex_linear) { /* SDL 2.0.7 fixes the filter when the texture is made */
        if (tex) SDL_DestroyTexture(tex);
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, linear ? "1" : "0");
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, PIC_W, PIC_H);
        if (!tex) fprintf(stderr, "display: no texture (%s)\n", SDL_GetError());
        tex_linear = linear;
    }
    if (place.n) fprintf(stderr, "display: %dx%d, game %dx%d, integer %dx (%dx%d)\n", out_w, out_h, PIC_W, PIC_H, place.n,
        place.w, place.h);
    else fprintf(stderr, "display: %dx%d, game %dx%d, fit %.2fx%.2f (%dx%d)%s\n", out_w, out_h, PIC_W, PIC_H,
        (double)place.w / PIC_W, (double)place.h / PIC_H, place.w, place.h,
        place.h < PIC_H || place.w < PIC_W ? ", smaller than the game's own picture" : "");
}

static int display_open(void) {
    SDL_RendererInfo ri;
    Uint32 flags = SDL_WINDOW_FULLSCREEN_DESKTOP;
    int w = 640, h = 480;
    if (tex) return 1;
#ifdef UC_TEST
    const char *sz = getenv("ULTRACOMBO_TEST_SIZE");
    if (sz && sscanf(sz, "%dx%d", &w, &h) == 2) flags = 0;
#endif
    if (!SDL_WasInit(SDL_INIT_VIDEO) && SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 0;
    }
    win = SDL_CreateWindow("UltraCombo", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, w, h, flags);
    if (!win) { fprintf(stderr, "display: no window (%s)\n", SDL_GetError()); return 0; }
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
    if (!ren) { fprintf(stderr, "display: no renderer (%s)\n", SDL_GetError()); return 0; }
    if (!SDL_GetRendererInfo(ren, &ri)) fprintf(stderr, "Renderer: %s (%s%s)\n", ri.name,
        ri.flags & SDL_RENDERER_ACCELERATED ? "accelerated" : "software", ri.flags & SDL_RENDERER_PRESENTVSYNC ? ", vsync" : "");
    if (SDL_GetRendererOutputSize(ren, &out_w, &out_h)) { out_w = w; out_h = h; }
    SDL_ShowCursor(SDL_DISABLE);
    display_place();
    return tex != NULL;
}

static uint32_t blend(uint32_t under, uint32_t over) {
    uint32_t a = over >> 24, r = 0;
    a += a >> 7;
    for (int s = 0; s < 24; s += 8) r |= (((under >> s & 255) * (256 - a) + (over >> s & 255) * a) >> 8) << s;
    return r;
}

/* A game picture (15 bits, red lowest) into the texture, with the overlay on it if there is one; then on the screen.
   One picture a refresh: a second one would push the first out unseen. */
static void display_show(const uint16_t *pic, const uint32_t *over, void (*copied)(void)) {
    SDL_Rect d = { place.x, place.y, place.w, place.h };
    static unsigned last_seq;
    double a = now_ms(), b, at;
    unsigned seq;
    void *mem;
    int pitch;
    if (SDL_LockTexture(tex, NULL, &mem, &pitch)) return;
    for (int y = 0; y < PIC_H; ++y) {
        uint32_t *restrict o = (uint32_t *)((char *)mem + y * pitch);
        const uint16_t *restrict s = pic + y * PIC_W;
        for (int x = 0; x < PIC_W; ++x) {
            uint32_t p = s[x];
            uint32_t c = (p & 0x1f) << 19 | (p & 0x3e0) << 6 | (p & 0x7c00) >> 7;
            o[x] = c | (c >> 5 & 0x070707);
        }
        if (over)
            for (int x = 0; x < PIC_W; ++x)
                if (over[y * PIC_W + x] >> 24) o[x] = blend(o[x], over[y * PIC_W + x]);
    }
#ifdef UC_TEST
    void test_shot(const uint32_t *, int);
    test_shot(mem, pitch);
#endif
    if (copied) copied(); /* the picture itself is not needed any more */
    SDL_UnlockTexture(tex);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, NULL, &d);
#ifdef UC_TEST
    void test_shot_window(void);
    test_shot_window();
#endif
    b = now_ms();
    t_upload += b - a;
    if (vblank(0, &at, &seq)) {
        if (seq == last_seq && vblank(1, &at, &seq)) b = now_ms();
        last_seq = seq;
    }
    SDL_RenderPresent(ren);
    t_present += now_ms() - b;
}

/* ---- sound ------------------------------------------------------------------------------------------------------ */
static ring_t ring = { .refill = FILL * 3 / 4 };
static SDL_AudioDeviceID adev;
static int quiet = 1; /* the game stands: an empty ring is no underrun */

static void audio_cb(void *u, Uint8 *s, int len) {
    (void)u;
    ring_pull(&ring, (int16_t *)s, (uint32_t)len / 4, __atomic_load_n(&quiet, __ATOMIC_RELAXED));
}

#ifdef UC_TEST
static void *test_card(void *a) { /* a sound card with an exact clock; SDL's own stand-ins are some percent off */
    int16_t b[1024];
    for (double t = now_ms();; sleep_until(t += 512e3 / RATE)) audio_cb(NULL, (Uint8 *)b, sizeof b);
    return a;
}
#endif

static void audio_open(void) {
    SDL_AudioSpec want, have;
#ifdef UC_TEST
    pthread_t t;
    if (!getenv("ULTRACOMBO_TEST_SDL_AUDIO")) { pthread_create(&t, NULL, test_card, NULL); return; }
#endif
    for (int i = 0; i < 8; ++i) {
        if (i == 5) {
            if (!getenv("AUDIODEV")) break;
            fprintf(stderr, "audio: trying without AUDIODEV\n");
            unsetenv("AUDIODEV");
        }
        if (!SDL_WasInit(SDL_INIT_AUDIO) && SDL_InitSubSystem(SDL_INIT_AUDIO)) fprintf(stderr, "audio: %s\n", SDL_GetError());
        SDL_zero(want);
        want.freq = RATE; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 512; want.callback = audio_cb;
        adev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0); /* SDL converts if the card differs */
        if (adev) {
            fprintf(stderr, "audio: opened, %d Hz, %d channels, S16, %d frames a buffer (%s, AUDIODEV=%s)\n", have.freq,
                have.channels, have.samples, SDL_GetCurrentAudioDriver(), getenv("AUDIODEV") ? getenv("AUDIODEV") : "unset");
            SDL_PauseAudioDevice(adev, 0);
            return;
        }
        fprintf(stderr, "audio: %s\n", SDL_GetError());
        SDL_Delay(200);
    }
    fprintf(stderr, "audio: no sound\n");
}

/* What the board has made so far, resampled (usually from 31250 Hz) into the ring. speed: how much faster than the
   original the game runs, corrected so that the ring neither runs dry nor piles up. */
static _Atomic int loudest;
static int volume_pct = VOLUME_DEFAULT; /* set before the threads start */
static void sound_out(int discard, double speed) {
    static int16_t in[8192], out[2 * 16384];
    static double pos;
    static int prev;
    int n = sound_fetch(in, 8192), m = 0, most = 0;
    if (discard) { pos = 0; return; }
    double step = sound_rate() / RATE * speed;
    while (pos < n && m < 16384) {
        int i = (int)pos, a = i ? in[i - 1] : prev, b = in[i], v = volume_apply((int)(a + (b - a) * (pos - i)), volume_pct);
        out[m * 2] = out[m * 2 + 1] = (int16_t)v;
        if (abs(v) > most) most = abs(v);
        ++m;
        pos += step;
    }
    pos -= n;
    if (n) prev = in[n - 1];
    if (most > atomic_load_explicit(&loudest, memory_order_relaxed)) atomic_store_explicit(&loudest, most, memory_order_relaxed);
    ring_push(&ring, out, (uint32_t)m);
}

/* ---- the game's thread ------------------------------------------------------------------------------------------ */
#define NPICS 3 /* one being copied, one waiting, one being written */
static uint16_t pics[NPICS][PIC_W * PIC_H];
static unsigned pic_made, pic_taken;    /* counts, under mu; picture n is in pics[n % NPICS] */
static unsigned pic_skipped;
static pthread_t th_emu;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static int want_pause = 1, is_paused, want_stop, threads_on; /* under mu, but threads_on */
static unsigned held[2];                /* the main thread writes, the game's reads */
static int action;                      /* ACT_*, from the game's thread to the main one */
static input_t input;
static double emu_busy, emu_worst;      /* under mu */
static double vbl_period;
static _Atomic unsigned frame_no;       /* the machine's frame, for the main thread */
#ifdef UC_TEST
static unsigned test_go;                /* lock step: frames the main thread has allowed, under mu */
static int test_step;
#endif

static void *emu_main(void *arg) {
    double period = vbl_period ? vbl_period : 1e3 / FRAME_HZ, next = now_ms(), avgfill = FILL, t, at;
    const double speed = 1e3 / FRAME_HZ / period;
    unsigned seq, flush = 0;
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&mu);
        if (want_pause || want_stop) {
            is_paused = 1;
            pthread_cond_broadcast(&cv);
            while (want_pause && !want_stop) pthread_cond_wait(&cv, &mu);
            is_paused = 0;
            next = now_ms();
            avgfill = FILL;
        }
#ifdef UC_TEST
        while (test_step && !test_go && !want_pause && !want_stop) pthread_cond_wait(&cv, &mu);
        if (want_pause && !want_stop) { pthread_mutex_unlock(&mu); continue; }
#endif
        int stop = want_stop;
        pthread_mutex_unlock(&mu);
        if (stop) return NULL;

        /* the blank boot screens, as fast as they go and without sound */
        int boot = machine_frame() < (uint64_t)(cfg.boot_skip_frames > 0 ? cfg.boot_skip_frames : 0);
        unsigned h[2] = { __atomic_load_n(&held[0], __ATOMIC_RELAXED), __atomic_load_n(&held[1], __ATOMIC_RELAXED) };
        uint32_t ports[2];
        int act = input_step(&input, h, ports);
        if (act) __atomic_store_n(&action, act, __ATOMIC_RELEASE);
        hw.p1 = ~ports[0];
        hw.p2 = ~ports[1];
        t = now_ms();
        run_frame();
        frame_no = (unsigned)machine_frame();
        avgfill += (ring_fill(&ring) - avgfill) * 0.05;
        double off = (avgfill - FILL) / FILL;
        sound_out(boot, speed * (1 + 0.005 * (off > 1 ? 1 : off < -1 ? -1 : off)));
        t = now_ms() - t;
        if (++flush % 600 == 0) ide_flush(); /* the game's own settings and scores, if it changed them */

        /* hand the picture over; when the last one has not even been started, the display is behind: it is dropped */
        pthread_mutex_lock(&mu);
        emu_busy += t;
        if (t > emu_worst) emu_worst = t;
        while (!frameskip && pic_made - pic_taken > 1 && !want_pause && !want_stop) pthread_cond_wait(&cv, &mu);
        unsigned n = pic_made;
        int full = pic_made - pic_taken > 1;
        pthread_mutex_unlock(&mu);
        if (!full) memcpy(pics[n % NPICS], video_base(), sizeof pics[0]);
        pthread_mutex_lock(&mu);
#ifdef UC_TEST
        test_go = 0;
#endif
        if (full) ++pic_skipped;
        else ++pic_made;
        pthread_cond_broadcast(&cv);
        pthread_mutex_unlock(&mu);
#ifdef UC_TEST
        if (test_step) continue;
#endif
        if (boot) { next = now_ms(); continue; }
        next += period;
        if (vbl_period && vblank(0, &at, &seq)) { /* stay on the refresh: the clocks drift */
            double k = (next - at) / period;
            next = at + (double)(long)(k + 0.5) * period;
        }
        t = now_ms();
        if (t > next + 3 * period) next = t;
        else if (t < next) sleep_until(next);
    }
}

static double prof_t0; /* start of the profile line's 120 pictures; 0: start again, the menu was open */
static void emu_pause(void) { /* afterwards the machine stands, sound board included */
    if (!threads_on) return;
    pthread_mutex_lock(&mu);
    want_pause = 1;
    pthread_cond_broadcast(&cv);
    while (!is_paused) pthread_cond_wait(&cv, &mu);
    pthread_mutex_unlock(&mu);
    sound_sync();
    ide_flush();
    __atomic_store_n(&quiet, 1, __ATOMIC_RELAXED);
}
static void emu_resume(void) {
    unsigned h[2] = { held[0], held[1] };
    input_resume(&input, h);
    __atomic_store_n(&action, ACT_NONE, __ATOMIC_RELAXED);
    uint32_t f = ring_fill(&ring);
    if (f < FILL) ring_push(&ring, NULL, FILL - f);
    __atomic_store_n(&quiet, 0, __ATOMIC_RELAXED);
    prof_t0 = 0;
    pthread_mutex_lock(&mu);
    want_pause = 0;
    pthread_cond_broadcast(&cv);
    pthread_mutex_unlock(&mu);
}
static int emu_start(void) {
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 4 << 20);
    int e = pthread_create(&th_emu, &a, emu_main, NULL);
    pthread_attr_destroy(&a);
    if (e) { fprintf(stderr, "no thread for the game (%s)\n", strerror(e)); return 0; }
    threads_on = 1;
    return 1;
}
static void emu_stop(void) {
    if (!threads_on) return;
    emu_pause();
    pthread_mutex_lock(&mu);
    want_stop = 1;
    pthread_cond_broadcast(&cv);
    pthread_mutex_unlock(&mu);
    pthread_join(th_emu, NULL);
    sound_use_thread(false);
    threads_on = 0;
}

/* ---- events ----------------------------------------------------------------------------------------------------- */
static int running = 1, in_menu, sel;
enum { K_NONE, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_CHOOSE, K_CLOSE, K_QUIT };

static int events(int *key) { /* 0: nothing more. What the menu gets: directions, choose (button 1), close (Start, Select) */
    static int logged;
    SDL_Event e;
    int p;
    *key = K_NONE;
    if (!SDL_PollEvent(&e)) return 0;
    if (e.type == SDL_QUIT) running = 0;
    if (e.type != SDL_KEYDOWN && e.type != SDL_KEYUP) return 1;
    unsigned b = in_map(e.key.keysym.scancode, &p);
    if (e.type == SDL_KEYUP) {
        if (b) __atomic_store_n(&held[p], held[p] & ~b, __ATOMIC_RELAXED);
        return 1;
    }
    if (!e.key.repeat && logged < 24) {
        ++logged;
        fprintf(stderr, "key: scancode %d (%s)%s\n", e.key.keysym.scancode, SDL_GetScancodeName(e.key.keysym.scancode),
            b ? ", the game's" : "");
    }
    if (!b) return 1;
    unsigned old = held[0] | held[1];
    __atomic_store_n(&held[p], held[p] | b, __ATOMIC_RELAXED);
    if (b == 1u << BTN_UP) *key = K_UP;
    else if (b == 1u << BTN_DOWN) *key = K_DOWN;
    else if (b == 1u << BTN_LEFT) *key = K_LEFT;
    else if (b == 1u << BTN_RIGHT) *key = K_RIGHT;
    else if (e.key.repeat) *key = K_NONE;
    else if (b == 1u << BTN_LQ && (old & START)) *key = K_QUIT; /* Start + button 4 */
    else if (b == 1u << BTN_HQ && !(old & START)) *key = K_CHOOSE;
    else if (b & (START | SELECT)) *key = K_CLOSE;
    return 1;
}

/* ---- the log ---------------------------------------------------------------------------------------------------- */
/* The log is on the card, which is mounted so that every write waits for it: a line held the picture up by two or three
   refreshes. So lines go into a pipe and a thread writes them. A crash note goes straight to the log. */
int crash_fd = 2; /* the log itself, for pandory_crash.c */
static pthread_t th_log;
static int log_on, log_file;
static void *log_main(void *a) {
    int f = *(int *)a;
    char b[4096];
    ssize_t n;
    while ((n = read(f, b, sizeof b)) > 0) if (write(log_file, b, (size_t)n) < 0) break;
    close(f);
    return NULL;
}
static void log_start(void) {
    static int p[2];
    if (pipe2(p, O_CLOEXEC)) return;
    log_file = dup(2);
    if (log_file < 0 || pthread_create(&th_log, NULL, log_main, &p[0])) { close(p[0]); close(p[1]); return; }
    crash_fd = log_file;
    fcntl(p[1], F_SETFL, O_NONBLOCK); /* a card that hangs: lines are lost, the game goes on */
    dup2(p[1], 2);
    close(p[1]);
    log_on = 1;
}
static void log_stop(void) {
    if (!log_on) return;
    dup2(log_file, 2); /* closes the pipe: the thread writes the rest and ends */
    crash_fd = 2;
    pthread_join(th_log, NULL);
    log_on = 0;
}

/* ---- the disk image --------------------------------------------------------------------------------------------- */
/* A read from the card can take 100 ms, which stops the game. So a second thread reads first, and the kernel keeps what it
   read in memory nobody else needs: the whole image at the start when it is small enough (Killer Instinct, 125 MB), else
   (Killer Instinct 2, 436 MB) always the next few MB after the place where the game reads. */
#define DISK_WHOLE (160ll << 20)
#define DISK_AHEAD (3ll << 20)
static pthread_t th_disk;
static int disk_on;
static pthread_t th_snd;
static _Atomic int disk_stop;
static void *disk_main(void *a) {
    int f = ide_raw_fd();
    char *b = malloc(1 << 17);
    long long n = 0;
    ssize_t k;
    double t = now_ms();
    if (f < 0 || !b) { free(b); return a; }
    if ((long long)ide_image_size() <= DISK_WHOLE) {
        while (!disk_stop && (k = pread(f, b, 1 << 17, (off_t)n)) > 0) n += k;
        fprintf(stderr, "disk: %lld MB read ahead in %.1f s\n", n >> 20, (now_ms() - t) / 1e3);
    } else {
        long long at = -1, from = 0, end = 0;
        fprintf(stderr, "disk: %lld MB, read a little ahead of the game\n", (long long)ide_image_size() >> 20);
        while (!disk_stop) {
            long long p = (long long)atomic_load(&ide_at_kb) << 10;
            if (p != at) { at = p; if (p < from || p > end) from = end = p; }
            if (end >= at + DISK_AHEAD || (k = pread(f, b, 1 << 17, (off_t)end)) <= 0) { SDL_Delay(5); continue; }
            end += k;
            n += k;
        }
        fprintf(stderr, "disk: %lld MB read ahead\n", n >> 20);
    }
    free(b);
    return a;
}
/* The code itself is read from the card when it is first used, a page at a time: that was a frame of 80 ms at the start of a
   fight. So all of it is read before the game starts, and stays. */
static int code_segments(struct dl_phdr_info *o, size_t n, void *sum) {
    (void)n;
    for (int i = 0; i < o->dlpi_phnum; ++i) {
        const ElfW(Phdr) *h = &o->dlpi_phdr[i];
        uintptr_t from = (o->dlpi_addr + h->p_vaddr) & ~(uintptr_t)4095, to = o->dlpi_addr + h->p_vaddr + h->p_filesz;
        if (h->p_type != PT_LOAD || !h->p_filesz || h->p_filesz > 32u << 20) continue;
        if (!mlock((void *)from, to - from)) *(size_t *)sum += to - from;
    }
    return 0;
}
static void code_into_memory(void) {
    size_t sum = 0;
    double t = now_ms();
    dl_iterate_phdr(code_segments, &sum);
    fprintf(stderr, "code: %.1f MB held in memory, read in %.0f ms\n", sum / 1048576.0, now_ms() - t);
}
/* The kernel handles USB on the first core: the game and the sound board keep off it and off each other */
static void pin(pthread_t t, int core, const char *what) {
    cpu_set_t s;
    if (sysconf(_SC_NPROCESSORS_ONLN) != 4) return;
    CPU_ZERO(&s);
    CPU_SET(core, &s);
    int e = pthread_setaffinity_np(t, sizeof s, &s);
    fprintf(stderr, "core %d: %s%s\n", core, what, e ? " (refused)" : "");
}

/* ---- save states ------------------------------------------------------------------------------------------------ */
static int slot(void) { return cfg.state_slot >= 1 && cfg.state_slot <= 9 ? cfg.state_slot : 1; }
/* A state is 8 MB, and the card takes seconds to write that: it goes to memory (/tmp) at once and to the card behind the
   game's back. Whoever needs the file, or the next save, waits for the writer. */
static pthread_t th_save;
static int saving;
static char save_from[256], save_to[4200];
static void *save_main(void *a) {
    char tmp[4210], *b = malloc(1 << 16);
    size_t n;
    snprintf(tmp, sizeof tmp, "%s.new", save_to);
    double t = now_ms();
    FILE *i = fopen(save_from, "rb"), *o = fopen(tmp, "wb");
    int ok = i && o && b;
    while (ok && (n = fread(b, 1, 1 << 16, i))) ok = fwrite(b, 1, n, o) == n;
    if (ok) ok = !ferror(i);
    if (i) fclose(i);
    if (o) ok &= !fclose(o);
    if (ok) ok = !rename(tmp, save_to);
    if (!ok) remove(tmp);
    remove(save_from);
    free(b);
    fprintf(stderr, "state: %s %s, %.1f s\n", save_to, ok ? "written" : "NOT written", (now_ms() - t) / 1e3);
    return a;
}
static void save_wait(void) { if (saving) { pthread_join(th_save, NULL); saving = 0; } }

static void state_do(int save) { /* the machine stands */
    char path[4200];
    save_wait();
    snprintf(path, sizeof path, "%ssaves/%s-slot%d.state", data_dir(), game.id, slot());
    if (save) {
        const char *mem = getenv("TMPDIR");
        snprintf(save_from, sizeof save_from, "%s/ultracombo-%d.state", mem && *mem ? mem : "/tmp", (int)getpid());
        snprintf(save_to, sizeof save_to, "%s", path);
        int ok = state_save_file(save_from);
        if (ok) saving = !pthread_create(&th_save, NULL, save_main, NULL);
        else { remove(save_from); ok = state_save_file(path); } /* no room there: the slow way */
        if (ok && !saving && !access(save_from, F_OK)) save_main(NULL);
        if (ok) osd_message("Saved in slot %d", slot());
        else osd_message("Could not save");
        fprintf(stderr, "state: slot %d %s, frame %u\n", slot(), ok ? "saved" : "NOT saved", (unsigned)machine_frame());
        return;
    }
    if (access(path, R_OK)) { osd_message("Slot %d is empty", slot()); return; }
    int ok = state_load_file(path);
    if (ok) osd_message("Loaded slot %d", slot());
    else osd_message("Slot %d does not fit this version", slot());
    frame_no = (unsigned)machine_frame();
    fprintf(stderr, "state: slot %d %s, frame %u\n", slot(), ok ? "loaded" : "does not fit", (unsigned)machine_frame());
    hw.instant_disk = cfg.disk_speed == 1;
}

/* ---- menu ------------------------------------------------------------------------------------------------------- */
enum { I_RESUME, I_SAVE, I_LOAD, I_SLOT, I_SCALE, I_DIFFICULTY, I_FREEPLAY, I_BLOOD, I_BLOODCOL, I_FINISH, I_DEMO, I_DISK,
    I_RESET, I_QUIT, I_COUNT };
static int boot_difficulty;

static void menu_open(void) { emu_pause(); in_menu = 1; sel = I_RESUME; }
static void menu_close(void) { config_save(); in_menu = 0; emu_resume(); }
static void game_reset(void) {
    hw.dsw = config_dsw();
    hw.instant_disk = cfg.disk_speed == 1;
    machine_reset();
    boot_difficulty = adjust_difficulty();
}

static void menu_draw(void) {
    static const char *const onoff[] = { "Off", "On" }, *const scales[] = { "4:3", "whole pixels", "full screen", "automatic" },
        *const blood[] = { "None", "Low", "Medium", "High" },
        *const diff[] = { "?", "Extra easy", "Easy", "Medium", "Hard", "Extra hard" };
    static char b[I_COUNT][72];
    const char *items[I_COUNT];
    int d = adjust_difficulty(), pending = config_dsw() != hw.dsw || d != boot_difficulty;
    snprintf(b[I_RESUME], 72, "Resume");
    snprintf(b[I_SAVE], 72, "Save state");
    snprintf(b[I_LOAD], 72, "Load state");
    snprintf(b[I_SLOT], 72, "Slot\t< %d >", slot());
    snprintf(b[I_SCALE], 72, "Picture\t< %s >", scale_env >= 0 ? "set by launcher" : scales[cfg.scale_mode & 3]);
    snprintf(b[I_DIFFICULTY], 72, "CPU difficulty\t< %s >", diff[d > 0 ? d : 0]);
    snprintf(b[I_FREEPLAY], 72, "Free play\t%s", onoff[cfg.free_play]);
    snprintf(b[I_BLOOD], 72, "Blood\t< %s >", blood[cfg.blood & 3]);
    snprintf(b[I_BLOODCOL], 72, "Blood colour\t< %s >", cfg.blood_colour ? "White" : "Red");
    snprintf(b[I_FINISH], 72, "Finishing moves\t%s", onoff[cfg.finishing_moves]);
    snprintf(b[I_DEMO], 72, "Attract mode sound\t%s", onoff[cfg.demo_sounds]);
    snprintf(b[I_DISK], 72, "Disk loading\t< %s >", cfg.disk_speed ? "Instant" : "Original drive");
    snprintf(b[I_RESET], 72, "Reset game");
    snprintf(b[I_QUIT], 72, "Quit");
    for (int i = 0; i < I_COUNT; ++i) items[i] = b[i];
    osd_clear(ov);
    osd_menu(ov, game.title, items, I_COUNT, sel, pending ? "CHANGES APPLY AFTER RESET GAME" : "BUTTON 1: CHOOSE   START: CLOSE");
    osd_draw(ov, NULL);
    display_show(video_base(), ov, NULL);
}

static int wrap(int v, int n) { return (v + n) % n; }
static void menu_key(int k) {
    int d = k == K_LEFT ? -1 : k == K_RIGHT || k == K_CHOOSE ? 1 : 0;
    if (k == K_QUIT) { running = 0; return; }
    if (k == K_CLOSE) { menu_close(); return; }
    if (k == K_UP) sel = wrap(sel - 1, I_COUNT);
    if (k == K_DOWN) sel = wrap(sel + 1, I_COUNT);
    if (!d) return;
    switch (sel) {
    case I_SLOT: cfg.state_slot = 1 + wrap(slot() - 1 + d, 9); break;
    case I_SCALE: if (scale_env < 0) { cfg.scale_mode = wrap(cfg.scale_mode + d, 4); display_place(); } break;
    case I_DIFFICULTY: {
        int l = adjust_difficulty();
        if (l > 0) { adjust_set_difficulty(1 + wrap(l - 1 + d, 5)); }
        else osd_message("Not known yet: start the game once");
        break;
    }
    case I_FREEPLAY: cfg.free_play = !cfg.free_play; break;
    case I_BLOOD: cfg.blood = wrap(cfg.blood + d, 4); break;
    case I_BLOODCOL: cfg.blood_colour = !cfg.blood_colour; break;
    case I_FINISH: cfg.finishing_moves = !cfg.finishing_moves; break;
    case I_DEMO: cfg.demo_sounds = !cfg.demo_sounds; break;
    case I_DISK: cfg.disk_speed = !cfg.disk_speed; hw.instant_disk = cfg.disk_speed == 1; break;
    }
    if (k != K_CHOOSE) return;
    switch (sel) {
    case I_RESUME: menu_close(); break;
    case I_SAVE: state_do(1); menu_close(); break;
    case I_LOAD: state_do(0); menu_close(); break;
    case I_RESET: game_reset(); menu_close(); break;
    case I_QUIT: running = 0; break;
    }
}

/* ---- text screens ----------------------------------------------------------------------------------------------- */
const game_t *picker_choose(const game_t *const *games, const bool *installed, int initial) {
    return installed[initial] ? games[initial] : games[!initial];
}
int picker_welcome(const game_t *const *games, const char *folder, const char *alt, bool (*found)(void)) {
    (void)games; (void)folder; (void)alt; (void)found;
    return -1;
}
/* Something is missing: say so on the screen until a button is pressed, for half a minute at most */
bool picker_message(const char *title, const char *text) {
    static const uint16_t black[PIC_W * PIC_H];
    if (!display_open()) return false;
    osd_clear(ov);
    osd_text(ov, 8, 8, title, 0xffc040);
    int y = 24;
    for (const char *s = text; *s && y < 220; y += 10) {
        char line[52];
        int n = 0, cut = 0;
        while (s[n] && s[n] != '\n' && n < 50) { if (s[n] == ' ') cut = n; ++n; }
        if (n == 50 && s[n] && s[n] != '\n' && s[n] != ' ' && cut > 20) n = cut;
        snprintf(line, sizeof line, "%.*s", n, s);
        osd_text(ov, 8, y, line, 0xffffff);
        s += n;
        if (*s == '\n' || *s == ' ') ++s;
    }
    osd_text(ov, 8, 228, "PRESS A BUTTON", 0x80ff80);
    for (double t = now_ms(); now_ms() - t < 30000;) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) if (e.type == SDL_QUIT || (e.type == SDL_KEYDOWN && !e.key.repeat)) return true;
        display_show(black, ov, NULL);
        SDL_Delay(30);
    }
    return true;
}

#ifdef UC_TEST
#include "tests/test_hooks.h"
#endif

/* ---- one picture of the game ------------------------------------------------------------------------------------ */
static void profile_line(void) {
    static unsigned n;
    static double b0, u0, p0, last, gap;
    static uint32_t s0;
    static unsigned k0;
    double t = now_ms();
    if (!prof_t0) n = 120; /* the first one, or the menu was open: start again */
    else if (t - last > gap) gap = t - last;
    last = t;
    if (++n < 120) return;
    pthread_mutex_lock(&mu);
    double busy = emu_busy, worst = emu_worst;
    unsigned skipped = pic_skipped;
    emu_worst = 0;
    pthread_mutex_unlock(&mu);
    uint32_t snd = atomic_exchange(&sound_us, 0), disk = atomic_exchange(&ide_wait_us, 0), disk_worst = atomic_exchange(&ide_wait_worst_us, 0);
    if (prof_t0) {
        double f = n + (skipped - k0);
        long rss = 0;
        FILE *m = fopen("/proc/self/statm", "r");
        if (m) { if (fscanf(m, "%*d %ld", &rss) != 1) rss = 0; fclose(m); }
        fprintf(stderr, "profile: %.1f fps | game %.1f (worst %.1f) | sound %.1f | picture %.1f (upload %.1f present %.1f) ms a "
            "frame, side by side | longest %.0f ms between pictures | %u of %.0f pictures skipped | %u waits for sound | disk %.1f (worst %.1f) | waiting %u, underruns %u, loudest %d | %s | %ld MB\n",
            f * 1e3 / (t - prof_t0), (busy - b0) / f, worst, snd / 1e3 / f, (t_upload + t_present - u0 - p0) / n, (t_upload - u0) / n,
            (t_present - p0) / n, gap, skipped - k0, f, sound_waits - s0, disk / 1e3 / f, disk_worst / 1e3, ring_fill(&ring), __atomic_load_n(&ring.underruns, __ATOMIC_RELAXED), loudest,
            rec_enabled ? "translated" : "INTERPRETER", rss * 4 / 1024);
    }
    prof_t0 = t; b0 = busy; u0 = t_upload; p0 = t_present; s0 = sound_waits; k0 = skipped; loudest = 0; gap = 0;
    n = 0;
}

/* Its place is free before the wait for the refresh: so one picture can wait there and another in the queue, and a frame
   that takes too long is made up for without a gap on the screen. */
static void pic_free(void) {
    pthread_mutex_lock(&mu);
    ++pic_taken;
    pthread_cond_broadcast(&cv);
    pthread_mutex_unlock(&mu);
}

static void game_tick(void) {
    struct timespec w;
    clock_gettime(CLOCK_REALTIME, &w);
    w.tv_nsec += 20000000;
    if (w.tv_nsec >= 1000000000) { w.tv_nsec -= 1000000000; ++w.tv_sec; }
    pthread_mutex_lock(&mu);
    while (pic_made == pic_taken)
        if (pthread_cond_timedwait(&cv, &mu, &w)) break;
    unsigned have = pic_made - pic_taken, n = pic_taken;
    pthread_mutex_unlock(&mu);
    if (!have) return;
    osd_clear(ov);
    osd_draw(ov, NULL);
    int any = 0;
    for (int i = PIC_W * 220; i < PIC_W * PIC_H; i += 7) any |= ov[i] != 0; /* a message: its box is there */
    display_show(pics[n % NPICS], any ? ov : NULL, pic_free);
    if (profile) profile_line();
}

int frontend_main(void) {
    const char *e;
    int k;
    setvbuf(stderr, NULL, _IOLBF, 0);
    if ((e = getenv("ULTRACOMBO_SCALE"))) scale_env = !strcmp(e, "integer") ? SCALE_INTEGER : !strcmp(e, "fit") ? SCALE_FIT :
        !strcmp(e, "stretch") ? SCALE_STRETCH : -1;
    if ((e = getenv("ULTRACOMBO_FRAMESKIP"))) frameskip = atoi(e) != 0;
    if ((e = getenv("ULTRACOMBO_PROFILE"))) profile = atoi(e) != 0;
    log_start();
    fprintf(stderr, "ultracombo: Pandory DX build\nframe skip: %s\nprofile: %s\n", frameskip ? "on" : "off",
        profile ? "on" : "off (set ULTRACOMBO_PROFILE=1 in the launcher)");
    if (!display_open()) return 1;
    volume_pct = volume_from(getenv("ULTRACOMBO_VOLUME"));
    fprintf(stderr, "volume: %d%% of the game's own level\n", volume_pct);
    audio_open();
    if (!rec_enabled) { /* the game's code, made from the player's own files on a PC (make_game.sh) */
        char name[32], buf[4096], err[512];
        snprintf(name, sizeof name, "%s-code.so", game.id);
        const char *p = find_data(name, buf, sizeof buf), *full = p;
        char rel[64];
        if (!strchr(p, '/')) { snprintf(rel, sizeof rel, "./%s", p); full = rel; } /* dlopen would search the system for a bare name */
        if (rec_build_load_file(full, err, sizeof err)) fprintf(stderr, "game code: %s\n", p);
        else {
            fprintf(stderr, "game code: %s\n", err);
            snprintf(buf, sizeof buf, "%s is missing or was made by another version. Without it the game runs, but far too slowly.\n\n"
                "Make it on your PC with make_game.sh and copy it into the run folder.", name);
            picker_message("UltraCombo", buf);
        }
    }
    boot_difficulty = adjust_difficulty();
    sound_timing = profile;
    vbl_period = vblank_open();
    if (!getenv("ULTRACOMBO_SOUND_THREAD") || atoi(getenv("ULTRACOMBO_SOUND_THREAD"))) sound_use_thread(true);
#ifdef UC_TEST
    test_step = getenv("ULTRACOMBO_TEST_STEP") != NULL;
#endif
    frame_no = (unsigned)machine_frame();
    code_into_memory();
    if (!emu_start()) return 1;
    if (atoi(getenv("ULTRACOMBO_PIN") ? getenv("ULTRACOMBO_PIN") : "1")) {
        pin(th_emu, 3, "the game");
        if (sound_thread_id(&th_snd)) pin(th_snd, 2, "the sound board");
    }
    disk_on = !pthread_create(&th_disk, NULL, disk_main, NULL);
    emu_resume();

    while (running) {
        ++ticks;
#ifdef UC_TEST
        test_tick();
#endif
        while (running && events(&k)) if (k != K_NONE && in_menu) menu_key(k);
#ifdef UC_TEST
        if (!in_menu) test_allow();
#endif
        if (!running) break;
        if (in_menu) { menu_draw(); SDL_Delay(8); continue; }
        game_tick();
        int a = __atomic_exchange_n(&action, ACT_NONE, __ATOMIC_ACQUIRE);
        if (a == ACT_MENU) menu_open();
        if (a == ACT_QUIT) running = 0;
        if (a == ACT_SAVE || a == ACT_LOAD) { emu_pause(); state_do(a == ACT_SAVE); emu_resume(); }
    }
    emu_stop();
    save_wait();
    disk_stop = 1;
    if (disk_on) pthread_join(th_disk, NULL);
    ide_flush();
    config_save();
    if (adev) SDL_CloseAudioDevice(adev);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    fprintf(stderr, "bye\n");
    log_stop();
    return 0;
}
