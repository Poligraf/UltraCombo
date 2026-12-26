// Midway DCS (rev 1, "2K" external RAM) sound board: ADSP-2105 + 8 sound EPROMs.
#include "adsp.h"
#include "adsprec.h"
#include "sound.h"
#include "game.h"
#include <stdio.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define ROM_WORDS   0x800000u          // 16 MB 16-bit region, EPROMs on the low byte
#define BANK_WORDS  0x1000u
#define RING        65536

static uint16_t *rom;
static bool roms_ok;

static struct {                        // board state (saved in save states)
    uint32_t ext_pm[0x800];            // 2K x 24-bit, shared program/data RAM
    uint16_t bank;
    uint16_t input_data;
    bool     input_full;
    bool     held;                     // reset line asserted by the host
    double   rate;
} d;

static void board_reset(void);

// What happens to the board, in order: time slices, commands from the game
// and its reset line. The machine gives the DSP a few cycles every 256 CPU
// cycles; running thousands of those back to back instead keeps its code and
// state in the caches (about 4% faster overall). Nothing sees the board in
// between except through the functions below, and each of them first runs what
// is queued, with the same slices in the same order: the result is exactly as
// if every slice had run on time.
//
// With the sound thread (sound_use_thread) the queue is run by another core
// while the game goes on. The game sees one thing of the board: whether its
// last command has been read (sound_input_empty). The board is never ahead of
// the game, so once a command is seen read, it stays read; only while it is
// not does the game wait for the board to catch up. The result is the same.
enum { EV_RUN, EV_DATA, EV_RESET };
#define EVENT(t, v) ((uint32_t)(t) << 24 | (uint32_t)(v))
#define QUEUE 16384u                   // a frame is about 6600 slices of ~26 cycles
#define BATCH 512u                     // events handed over at a time
static uint32_t queue[QUEUE];
static unsigned added;                 // events the game's side has written
static _Atomic unsigned given;         // ... and handed over
static _Atomic unsigned done;          // events the board has been through
static _Atomic bool command_read = true;   // the board has read the last command (or was reset)

static struct {
    bool on;
    pthread_t id;
    pthread_mutex_t lock;
    pthread_cond_t work, caught_up;
    _Atomic bool sleeping, waited_for, quit;
} th = { .lock = PTHREAD_MUTEX_INITIALIZER, .work = PTHREAD_COND_INITIALIZER, .caught_up = PTHREAD_COND_INITIALIZER };

_Atomic bool sound_timing;                     // KI2_SPEED: time spent in the sound board
_Atomic uint32_t sound_us;
_Atomic unsigned sound_waits;                  // times the game's side had to wait for the board

static void run_event(uint32_t e)
{
    uint32_t v = e & 0xffffffu;
    switch (e >> 24) {
    case EV_RUN: if (!d.held) adsp_run((int)v); break;
    case EV_DATA:
        d.input_data = (uint16_t)v;
        d.input_full = true;
        adsp_set_irq(ADSP_IRQ2, true);
        break;
    case EV_RESET:
        if (!v) { d.held = true; board_reset(); }
        else d.held = false;
        break;
    }
}

static uint64_t now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}

// Run queued events from `done` up to `to`.
static void run_events(unsigned to)
{
    uint64_t t0 = sound_timing ? now_us() : 0;
#ifdef UC_TEST_SLOW_SOUND
    if (th.on) usleep(UC_TEST_SLOW_SOUND);      // tests only: a board that lags behind
#endif
    unsigned k = atomic_load_explicit(&done, memory_order_relaxed);
    for (; k != to; k++) {
        uint32_t e = queue[k % QUEUE];
        run_event(e);
        if (e >> 24 != EV_RUN) atomic_store_explicit(&done, k + 1, memory_order_release);
    }
    atomic_store(&done, k);
    if (sound_timing) atomic_fetch_add(&sound_us, (uint32_t)(now_us() - t0));
}

static void *sound_main(void *arg)
{
    (void)arg;
    for (;;) {
        unsigned at = atomic_load(&done), to = atomic_load(&given);
        if (at != to) {
            run_events(to - at > 128 ? at + 128 : to);      // short steps: the game may be waiting
            if (atomic_load(&th.waited_for)) {
                pthread_mutex_lock(&th.lock);
                pthread_cond_signal(&th.caught_up);
                pthread_mutex_unlock(&th.lock);
            }
            continue;
        }
        pthread_mutex_lock(&th.lock);
        atomic_store(&th.sleeping, true);
        while (atomic_load(&given) == atomic_load(&done) && !atomic_load(&th.quit)) pthread_cond_wait(&th.work, &th.lock);
        atomic_store(&th.sleeping, false);
        pthread_mutex_unlock(&th.lock);
        if (atomic_load(&th.quit) && atomic_load(&given) == atomic_load(&done)) return NULL;
    }
}

// Hand over what has been written.
static void give(void)
{
    if (!th.on || atomic_load_explicit(&given, memory_order_relaxed) == added) return;
    atomic_store(&given, added);
    if (atomic_load(&th.sleeping)) {
        pthread_mutex_lock(&th.lock);
        pthread_cond_signal(&th.work);
        pthread_mutex_unlock(&th.lock);
    }
}

// Wait until the board has been through event `to` - 1 (all of them: `added`),
// or, with `reading`, has read the last command.
static void wait_for(unsigned to, bool reading)
{
#define ENOUGH() ((int)(atomic_load(&done) - to) >= 0 || (reading && atomic_load(&command_read)))
    give();
    if (ENOUGH()) return;
    sound_waits++;
    pthread_mutex_lock(&th.lock);
    atomic_store(&th.waited_for, true);
    while (!ENOUGH()) pthread_cond_wait(&th.caught_up, &th.lock);
    atomic_store(&th.waited_for, false);
    pthread_mutex_unlock(&th.lock);
#undef ENOUGH
}

static void catch_up(void)
{
    if (th.on) { wait_for(added, false); return; }
    atomic_store_explicit(&given, added, memory_order_relaxed);
    run_events(added);
}

static void put(uint32_t e)
{
    if (added - atomic_load_explicit(&done, memory_order_acquire) >= QUEUE) {
        if (th.on) wait_for(added - QUEUE / 2, false);
        else catch_up();
    }
    queue[added++ % QUEUE] = e;
    if (th.on && added - atomic_load_explicit(&given, memory_order_relaxed) >= BATCH) give();
}

// Run the board on a thread of its own, or stop doing so. False: no thread.
bool sound_use_thread(bool on)
{
    if (on == th.on) return true;
    if (on) {
        catch_up();
        atomic_store(&th.quit, false);
        pthread_attr_t a;
        pthread_attr_init(&a);
        pthread_attr_setstacksize(&a, 1 << 20);
        int e = pthread_create(&th.id, &a, sound_main, NULL);
        pthread_attr_destroy(&a);
        if (e) { fprintf(stderr, "dcs: no sound thread (%s)\n", strerror(e)); return false; }
        return th.on = true;
    }
    catch_up();
    pthread_mutex_lock(&th.lock);
    atomic_store(&th.quit, true);
    pthread_cond_signal(&th.work);
    pthread_mutex_unlock(&th.lock);
    pthread_join(th.id, NULL);
    th.on = false;
    return true;
}

bool sound_thread_id(pthread_t *id) { if (th.on) *id = th.id; return th.on; }

void sound_sync(void) { catch_up(); }

static struct {                        // output to the host's audio, not machine state
    int16_t  ring[RING];
    _Atomic unsigned wpos;             // written by the board's side
    unsigned rpos;                     // read by the game's side
    _Atomic uint32_t rate_mhz;         // d.rate for the game's side, in 1/1000 Hz
    bool     log;
} output;

static void boot(void)
{
    // ADSP-21xx boot format: 4 bytes per instruction (MSB first), page length in byte 3
    const uint16_t *src = &rom[(d.bank * BANK_WORDS) % ROM_WORDS];
    uint32_t *ipm = adsp_internal_pm();
    int words = ((src[3] & 0xff) + 1) * 8;
    for (int i = 0; i < words && i < 0x400; i++)
        ipm[i] = (uint32_t)(src[i * 4] & 0xff) << 16 | (uint32_t)(src[i * 4 + 1] & 0xff) << 8 | (src[i * 4 + 2] & 0xff);
    adsp_code_reload();
}

// The 2K external RAM appears at program addresses 0x0800-0x1fff (three
// times) and, by its upper 16 bits, at data addresses 0x0000-0x1fff.
static void ext_changed(uint16_t i)
{
    for (uint16_t pm = 0x0800; pm < 0x2000; pm += 0x0800) adsp_pm_changed(pm | (i & 0x7ff));
}

static void board_reset(void)
{
    d.bank = 0;
    d.input_full = false;
    atomic_store(&command_read, true);
    adsp_reset();
    adsp_set_irq(ADSP_IRQ0, false);
    adsp_set_irq(ADSP_IRQ1, false);
    adsp_set_irq(ADSP_IRQ2, false);
    boot();
}

static uint32_t pm_read(uint16_t addr)
{
    if (addr >= 0x0800 && addr < 0x2000) return d.ext_pm[addr & 0x7ff];
    return 0;
}

static void pm_write(uint16_t addr, uint32_t v)
{
    if (addr >= 0x0800 && addr < 0x2000) { d.ext_pm[addr & 0x7ff] = v; ext_changed(addr); }
}

static uint16_t dm_read(uint16_t addr)
{
    if (addr < 0x2000) return (uint16_t)(d.ext_pm[addr & 0x7ff] >> 8);
    if (addr < 0x3000) return rom[((uint32_t)d.bank * BANK_WORDS + (addr - 0x2000)) % ROM_WORDS];
    if (addr >= 0x3400 && addr < 0x3800) {
        // reading the input latch acknowledges it
        // only if there was one: the game may just have queued the next command
        if (d.input_full) atomic_store(&command_read, true);
        d.input_full = false;
        adsp_set_irq(ADSP_IRQ2, false);
        return d.input_data;
    }
    return 0xffff;
}

static void dm_write(uint16_t addr, uint16_t v)
{
    if (addr < 0x2000) {
        uint32_t *p = &d.ext_pm[addr & 0x7ff];
        *p = ((uint32_t)v << 8) | (*p & 0xff);
        ext_changed(addr);
        return;
    }
    if (addr >= 0x3000 && addr < 0x3400) { d.bank = v & 0x7ff; return; }
    // 0x3400-0x37ff output latch: KI2 has no read-back path to the host
}

static void sample_out(int16_t s)
{
    unsigned w = atomic_load_explicit(&output.wpos, memory_order_relaxed);
    output.ring[w % RING] = s;
    atomic_store_explicit(&output.wpos, w + 1, memory_order_release);
}

static void sample_rate(double hz)
{
    if (output.log && hz != d.rate) fprintf(stderr, "dcs: sample rate %.1f Hz\n", hz);
    d.rate = hz;
    atomic_store_explicit(&output.rate_mhz, (uint32_t)(hz * 1000 + 0.5), memory_order_relaxed);
}

static void reboot(void)
{
    adsp_reset();
    boot();
}

static bool load_rom(const char *dir, const char *name, uint32_t word_offset)
{
    char path[4096];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return false; }
    uint8_t *buf = malloc(0x80000);
    size_t n = fread(buf, 1, 0x80000, f);
    fclose(f);
    for (size_t i = 0; i < n; i++) rom[word_offset + i] = 0xff00 | buf[i];
    free(buf);
    return n == 0x80000;
}

bool sound_init(const char *rom_dir)
{
    const char *const *names = game.sound_roms;
    output.log = getenv("KI2_LOG_SOUND") != NULL;
    rom = malloc(ROM_WORDS * sizeof(uint16_t));
    for (uint32_t i = 0; i < ROM_WORDS; i++) rom[i] = 0xffff;
    bool ok = true;
    for (int i = 0; i < 8; i++)
        ok &= load_rom(rom_dir, names[i], (uint32_t)i * 0x100000u);
    if (!ok) fprintf(stderr, "dcs: sound ROMs missing, running silent\n");
    roms_ok = ok;

    sound_power_on();
    return ok;
}

// Everything back to power-on, including the DSP's RAM (identical on every machine).
void sound_power_on(void)
{
    catch_up();
    static const adsp_hooks_t h = {
        .pm_read = pm_read, .pm_write = pm_write,
        .dm_read = dm_read, .dm_write = dm_write,
        .sample_out = sample_out, .sample_rate = sample_rate,
        .sysctl_reboot = reboot,
    };
    adsp_init(&h);
    memset(&d, 0, sizeof d);
    sample_rate(31250);
    board_reset();
}

void sound_reset_w(bool state)
{
    if (!state && output.log) fprintf(stderr, "dcs: reset asserted\n");
    if (!state) catch_up();                 // a command still waiting is lost with the reset
    put(EVENT(EV_RESET, state));
    give();
    if (!state) catch_up();
}

void sound_data_w(uint16_t data)
{
    if (output.log) fprintf(stderr, "dcs: cmd %04x\n", data);
    // a command not read yet is overwritten: which of them the board's next
    // read belongs to is only known once it has caught up
    if (!atomic_load(&command_read)) catch_up();
    if (atomic_load(&command_read)) atomic_store(&command_read, false);
    put(EVENT(EV_DATA, data));
    give();
}

bool sound_input_empty(void)
{
    if (atomic_load(&command_read)) return true;
#ifndef UC_TEST_BREAK_WAIT
    if (th.on) wait_for(added, true);
#else
    if (th.on) give();
#endif
    else catch_up();
    return atomic_load(&command_read);
}

size_t sound_state(uint8_t *buf, bool load)
{
    if (buf) catch_up();
    size_t n = sizeof d;
    if (buf && load) memcpy(&d, buf, sizeof d);
    else if (buf) memcpy(buf, &d, sizeof d);
    n += adsp_state(buf ? buf + n : NULL, load);
    if (buf && load) {
        adsp_code_reload();
        atomic_store(&command_read, !d.input_full);
        sample_rate(d.rate);
    }
    return n;
}

// The program images the profile names, read from U10 as the boot loader and
// the sound OS read them (4 bytes per word). None without the sound ROMs.
int sound_code_images(adsprec_image_t *out, int max)
{
    static uint32_t words[6][0x800];
    int n = 0;
    for (int i = 0; roms_ok && i < 6 && n < max && (game.sound_code[i].words || game.sound_code[i].boot); i++) {
        uint32_t at = game.sound_code[i].rom;
        int len = game.sound_code[i].boot ? ((rom[at + 3] & 0xff) + 1) * 8 : game.sound_code[i].words;
        if (game.sound_code[i].boot && len > 0x400) len = 0x400;
        if (len > 0x800) len = 0x800;
        for (int k = 0; k < len; k++) {
            const uint16_t *w = &rom[(at + 4 * (uint32_t)k) % ROM_WORDS];
            words[n][k] = (uint32_t)(w[0] & 0xff) << 16 | (uint32_t)(w[1] & 0xff) << 8 | (w[2] & 0xff);
        }
        out[n] = (adsprec_image_t){ game.sound_code[i].pm, (uint16_t)len, words[n] };
        n++;
    }
    return n;
}

void sound_run(int cycles)
{
    if (cycles > 0) put(EVENT(EV_RUN, cycles));
}

double sound_rate(void)
{
    if (!th.on) catch_up();
    return atomic_load_explicit(&output.rate_mhz, memory_order_relaxed) / 1000.0;
}

// With the sound thread: the samples there are so far, without waiting.
int sound_fetch(int16_t *out, int max)
{
    if (th.on) give();
    else catch_up();
    unsigned w = atomic_load_explicit(&output.wpos, memory_order_acquire);
    if (w - output.rpos > RING - 4096) output.rpos = w - (RING - 4096);     // nobody took them for long
    int n = 0;
    while (n < max && output.rpos != w) out[n++] = output.ring[output.rpos++ % RING];
    return n;
}
