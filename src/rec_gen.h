// Helpers included by the C files the recompiler generates.
//
// Linked into the program, the names below (cpu, ram, tlbc, rec_load, ...)
// are the program's own. In a module (REC_MODULE) they reach the program's
// state through the rec_host_t it handed over; REC_LOCALS, at the top of
// every function, copies the hottest pointers into locals so the compiler
// can keep them in registers.
#pragma once

#ifdef REC_MODULE
#include "rec_abi.h"

extern const rec_host_t *rec_host_;
extern cpu_t *rec_cpu_;
extern uint8_t *rec_ram_, *rec_dirty_;

static void rec_bind_(const rec_host_t *h)
{
    rec_host_ = h;
    rec_cpu_ = h->cpu;
    rec_ram_ = h->ram;
    rec_dirty_ = h->ram_dirty;
}

#define REC_LOCALS cpu_t *const cpu_l_ = rec_cpu_; uint8_t *const ram_l_ = rec_ram_; \
                   uint8_t *const dirty_l_ = rec_dirty_; (void)cpu_l_; (void)ram_l_; (void)dirty_l_;
#define cpu (*cpu_l_)
#define ram ram_l_
#define ram_dirty dirty_l_
#define tlbc (rec_host_->tlbc)
#define rec_code_lo (*rec_host_->code_lo)
#define rec_code_size (*rec_host_->code_size)
#define irq_dirty (*rec_host_->irq_dirty)
#define cpu_exc (*rec_host_->cpu_exc)
#define rec_deadline (*rec_host_->deadline)
#define rec_load (*rec_host_->load)
#define rec_store (*rec_host_->store)
#define rec_op (*rec_host_->op)

#else
#include "rec.h"
static void rec_bind_(const rec_host_t *h) { (void)h; }
#define REC_LOCALS
#endif

#if defined(__TINYC__)
// TinyCC (one of the compilers that may build a module on the player's
// machine) has neither gcc's overflow builtins nor 128-bit integers.
static int rec_add_ov(int32_t a, int32_t b, int32_t *r) { int64_t s = (int64_t)a + b; *r = (int32_t)s; return s != *r; }
static int rec_sub_ov(int32_t a, int32_t b, int32_t *r) { int64_t s = (int64_t)a - b; *r = (int32_t)s; return s != *r; }
#define __builtin_add_overflow(a, b, r) rec_add_ov((a), (b), (r))
#define __builtin_sub_overflow(a, b, r) rec_sub_ov((a), (b), (r))
#define REC_LOAD(T, v, p) ((v) = *(const T *)(p))
#define REC_STORE(T, p, v) (*(T *)(p) = (v))
#elif defined(REC_MODULE)
#define REC_LOAD(T, v, p) __builtin_memcpy(&(v), (p), sizeof(T))
#define REC_STORE(T, p, v) __builtin_memcpy((p), &(v), sizeof(T))
#else
#define REC_LOAD(T, v, p) memcpy(&(v), (p), sizeof(T))
#define REC_STORE(T, p, v) memcpy((p), &(v), sizeof(T))
#endif

#if defined(__TINYC__) || !defined(__SIZEOF_INT128__)     // no 128-bit integers
static void rec_mul64(uint64_t a, uint64_t b, uint64_t *hi, uint64_t *lo)
{
    uint64_t al = (uint32_t)a, ah = a >> 32, bl = (uint32_t)b, bh = b >> 32;
    uint64_t ll = al * bl, lh = al * bh, hl = ah * bl, hh = ah * bh;
    uint64_t mid = (ll >> 32) + (uint32_t)lh + (uint32_t)hl;
    *lo = (mid << 32) | (uint32_t)ll;
    *hi = hh + (lh >> 32) + (hl >> 32) + (mid >> 32);
}
#endif

#define R cpu.r
#define SX32(x) ((uint64_t)(int64_t)(int32_t)(x))
#define EXIT(t) do { cpu.pc = (t); cpu.npc = (t) + 4; return; } while (0)
// at a backward branch: give the dispatcher a chance to take interrupts / end the slice
#define STOP() (cpu.cycles >= rec_deadline || irq_dirty)

static inline void rec_mult(uint64_t rs, uint64_t rt)
{
    REC_LOCALS
    int64_t p = (int64_t)(int32_t)rs * (int32_t)rt;
    cpu.lo = SX32((uint32_t)p); cpu.hi = SX32((uint32_t)(p >> 32));
}
static inline void rec_multu(uint64_t rs, uint64_t rt)
{
    REC_LOCALS
    uint64_t p = (uint64_t)(uint32_t)rs * (uint32_t)rt;
    cpu.lo = SX32((uint32_t)p); cpu.hi = SX32((uint32_t)(p >> 32));
}
static inline void rec_div(uint64_t rs, uint64_t rt)
{
    REC_LOCALS
    int32_t a = (int32_t)rs, b = (int32_t)rt;
    if (b == 0) { cpu.lo = SX32(a < 0 ? 1 : 0xffffffffu); cpu.hi = SX32(a); }
    else if (a == INT32_MIN && b == -1) { cpu.lo = SX32(a); cpu.hi = 0; }
    else { cpu.lo = SX32(a / b); cpu.hi = SX32(a % b); }
}
static inline void rec_divu(uint64_t rs, uint64_t rt)
{
    REC_LOCALS
    uint32_t a = (uint32_t)rs, b = (uint32_t)rt;
    if (b == 0) { cpu.lo = SX32(0xffffffffu); cpu.hi = SX32(a); }
    else { cpu.lo = SX32(a / b); cpu.hi = SX32(a % b); }
}
#if defined(__TINYC__) || !defined(__SIZEOF_INT128__)
static inline void rec_dmultu(uint64_t rs, uint64_t rt) { REC_LOCALS rec_mul64(rs, rt, &cpu.hi, &cpu.lo); }
static inline void rec_dmult(uint64_t rs, uint64_t rt)
{
    REC_LOCALS
    rec_mul64(rs, rt, &cpu.hi, &cpu.lo);                  // signed: correct the high half
    if ((int64_t)rs < 0) cpu.hi -= rt;
    if ((int64_t)rt < 0) cpu.hi -= rs;
}
#else
static inline void rec_dmult(uint64_t rs, uint64_t rt)
{
    REC_LOCALS
    __int128 p = (__int128)(int64_t)rs * (int64_t)rt;
    cpu.lo = (uint64_t)p; cpu.hi = (uint64_t)(p >> 64);
}
static inline void rec_dmultu(uint64_t rs, uint64_t rt)
{
    REC_LOCALS
    unsigned __int128 p = (unsigned __int128)rs * rt;
    cpu.lo = (uint64_t)p; cpu.hi = (uint64_t)(p >> 64);
}
#endif
static inline void rec_ddiv(uint64_t rs, uint64_t rt)
{
    REC_LOCALS
    int64_t a = (int64_t)rs, b = (int64_t)rt;
    if (b == 0) { cpu.lo = a < 0 ? 1 : ~0ull; cpu.hi = a; }
    else if (a == INT64_MIN && b == -1) { cpu.lo = a; cpu.hi = 0; }
    else { cpu.lo = a / b; cpu.hi = a % b; }
}
static inline void rec_ddivu(uint64_t rs, uint64_t rt)
{
    REC_LOCALS
    if (rt == 0) { cpu.lo = ~0ull; cpu.hi = rs; }
    else { cpu.lo = rs / rt; cpu.hi = rs % rt; }
}

// Host memory for a guest address, or NULL when the slow path is needed:
// KSEG0/1 RAM directly (ram0 and ram2 are contiguous in `ram`), mapped
// addresses through the TLB page cache. Stores into the code image take the
// slow path so they invalidate it.
#define REC_PA(a) ((a) & 0x1fffffffu)
#define REC_TLBC(a, wr) (tlbc[((a) >> 12) & (TLBC_SIZE - 1)].tag == ((a) >> 12) + 1 &&             \
        tlbc[((a) >> 12) & (TLBC_SIZE - 1)].wr ? tlbc[((a) >> 12) & (TLBC_SIZE - 1)].wr + ((a) & 0xfff) : (uint8_t *)0)
#define rec_ld_ptr_(a) (((a) & 0xc0000000u) != 0x80000000u ? REC_TLBC(a, rd) :                     \
        REC_PA(a) < RAM0_SIZE ? ram + REC_PA(a) :                                                   \
        REC_PA(a) - 0x08000000u < RAM2_SIZE ? ram + RAM0_SIZE + (REC_PA(a) - 0x08000000u) : (uint8_t *)0)
#define rec_st_ptr_(a) (((a) & 0xc0000000u) != 0x80000000u ? REC_TLBC(a, wr) :                     \
        REC_PA(a) < RAM0_SIZE ? ram + REC_PA(a) :                                                   \
        REC_PA(a) - rec_code_lo < rec_code_size ? (uint8_t *)0 :                                    \
        REC_PA(a) - 0x08000000u < RAM2_SIZE ? ram + RAM0_SIZE + (REC_PA(a) - 0x08000000u) : (uint8_t *)0)
// every store into RAM marks its page for save states and rollback
#define ram_touch_(p) (ram_dirty[(size_t)((p) - ram) >> 12] = 1)

#define LD(T, dst, va, size, PC, DL) do {                                   \
        uint32_t _a = (va); uint8_t *_p = rec_ld_ptr_(_a); T _v;             \
        if (_p && !(_a & (size - 1))) REC_LOAD(T, _v, _p);                    \
        else { _v = (T)rec_load(_a, size, PC, DL); if (cpu_exc) return; }    \
        dst;                                                                 \
    } while (0)
#define ST(T, val, va, size, PC, DL) do {                                   \
        uint32_t _a = (va); uint8_t *_p = rec_st_ptr_(_a); T _v = (T)(val);  \
        if (_p && !(_a & (size - 1))) { REC_STORE(T, _p, _v); ram_touch_(_p); } \
        else { rec_store(_a, (uint64_t)_v, size, PC, DL); if (cpu_exc) return; } \
    } while (0)

// What functions open with, count cycles by, and wrap calls into the program
// with. The window variant at the end keeps the cycle count in a local.
#define REC_FN_LOCALS REC_LOCALS
#define CYCLES(n) (cpu.cycles += (n))
#define SYNC() ((void)0)
#define RELOAD() ((void)0)
// a call (its return address set): back to the dispatcher, which enters the function
#define CALL(t, ret, L) EXIT(t)
#define UN_LD(op, r, ea, PC, DL) do {                                       \
        uint64_t _t = R[r]; if (!rec_##op(&_t, ea, PC, DL)) return;           \
        if (r) R[r] = _t;                                                    \
    } while (0)
// ldr/ldl pair: 8 bytes from any address, in the order the game has them
#define LD_PAIR(r, ea, op1, off1, PC1, op2, off2, PC2) do {                 \
        uint32_t _e = (ea); uint64_t _t = R[r];                              \
        if (!rec_##op1(&_t, _e + off1, PC1, false)) return;                  \
        if (!rec_##op2(&_t, _e + off2, PC2, false)) return;                  \
        R[r] = _t;                                                           \
    } while (0)

// the halves of an unaligned 8-byte write to x, "sdl x+7" and "sdr x" in either order
#define SD_PAIR(v, x, op, off, PC, DL) do { if (!rec_##op(v, (x) + off, PC, DL)) return; } while (0)
#define SD_REST SD_PAIR

// Unaligned LWL/LWR/SWL/SWR/LDL/LDR/SDL/SDR: read (and write back) the
// aligned word containing ea, merging as the interpreter does. Return false
// when an exception was raised.
static inline bool rec_ld_aligned(uint64_t *w, uint32_t a, int size, uint32_t pc, bool dl)
{
    REC_LOCALS
    uint8_t *p = rec_ld_ptr_(a);
    if (p) {
        if (size == 8) REC_LOAD(uint64_t, *w, p);
        else { uint32_t v; REC_LOAD(uint32_t, v, p); *w = v; }
        return true;
    }
    *w = rec_load(a, size, pc, dl);
    return !cpu_exc;
}
static inline bool rec_st_aligned(uint64_t w, uint32_t a, int size, uint32_t pc, bool dl)
{
    REC_LOCALS
    uint8_t *p = rec_st_ptr_(a);
    if (p) {
        if (size == 8) REC_STORE(uint64_t, p, w);
        else { uint32_t v = (uint32_t)w; REC_STORE(uint32_t, p, v); }
        ram_touch_(p);
        return true;
    }
    rec_store(a, w, size, pc, dl);
    return !cpu_exc;
}
static inline bool rec_lwl(uint64_t *rt, uint32_t ea, uint32_t pc, bool dl)
{
    uint64_t w; if (!rec_ld_aligned(&w, ea & ~3u, 4, pc, dl)) return false;
    int sh = 8 * (3 - (ea & 3));
    uint32_t keep = sh ? ((1u << sh) - 1) : 0;
    *rt = SX32(((uint32_t)*rt & keep) | ((uint32_t)w << sh));
    return true;
}
static inline bool rec_lwr(uint64_t *rt, uint32_t ea, uint32_t pc, bool dl)
{
    uint64_t w; if (!rec_ld_aligned(&w, ea & ~3u, 4, pc, dl)) return false;
    int sh = 8 * (ea & 3);
    uint32_t keep = sh ? ~(0xffffffffu >> sh) : 0;
    uint32_t v = ((uint32_t)*rt & keep) | ((uint32_t)w >> sh);
    *rt = sh ? ((*rt & 0xffffffff00000000ull) | v) : SX32(v);
    return true;
}
static inline bool rec_ldl(uint64_t *rt, uint32_t ea, uint32_t pc, bool dl)
{
    uint64_t w; if (!rec_ld_aligned(&w, ea & ~7u, 8, pc, dl)) return false;
    int sh = 8 * (7 - (ea & 7));
    uint64_t keep = sh ? ((1ull << sh) - 1) : 0;
    *rt = (*rt & keep) | (w << sh);
    return true;
}
static inline bool rec_ldr(uint64_t *rt, uint32_t ea, uint32_t pc, bool dl)
{
    uint64_t w; if (!rec_ld_aligned(&w, ea & ~7u, 8, pc, dl)) return false;
    int sh = 8 * (ea & 7);
    uint64_t keep = sh ? ~(~0ull >> sh) : 0;
    *rt = (*rt & keep) | (w >> sh);
    return true;
}
static inline bool rec_swl(uint64_t rt, uint32_t ea, uint32_t pc, bool dl)
{
    uint64_t w; if (!rec_ld_aligned(&w, ea & ~3u, 4, pc, dl)) return false;
    int sh = 8 * (3 - (ea & 3));
    uint32_t mask = 0xffffffffu >> sh;
    return rec_st_aligned(((uint32_t)w & ~mask) | ((uint32_t)rt >> sh), ea & ~3u, 4, pc, dl);
}
static inline bool rec_swr(uint64_t rt, uint32_t ea, uint32_t pc, bool dl)
{
    uint64_t w; if (!rec_ld_aligned(&w, ea & ~3u, 4, pc, dl)) return false;
    int sh = 8 * (ea & 3);
    uint32_t mask = 0xffffffffu << sh;
    return rec_st_aligned(((uint32_t)w & ~mask) | ((uint32_t)rt << sh), ea & ~3u, 4, pc, dl);
}
static inline bool rec_sdl(uint64_t rt, uint32_t ea, uint32_t pc, bool dl)
{
    uint64_t w; if (!rec_ld_aligned(&w, ea & ~7u, 8, pc, dl)) return false;
    int sh = 8 * (7 - (ea & 7));
    uint64_t mask = ~0ull >> sh;
    return rec_st_aligned((w & ~mask) | (rt >> sh), ea & ~7u, 8, pc, dl);
}
static inline bool rec_sdr(uint64_t rt, uint32_t ea, uint32_t pc, bool dl)
{
    uint64_t w; if (!rec_ld_aligned(&w, ea & ~7u, 8, pc, dl)) return false;
    int sh = 8 * (ea & 7);
    uint64_t mask = ~0ull << sh;
    return rec_st_aligned((w & ~mask) | (rt << sh), ea & ~7u, 8, pc, dl);
}

// COP0 is usable in kernel mode, at exception level, or with Status.CU0 set.
static inline bool rec_cop0_usable(void)
{
    REC_LOCALS
    uint32_t sr = (uint32_t)cpu.cp0[CP0_STATUS];
    return !(sr & SR_KSU) || (sr & (SR_EXL | SR_ERL)) || (sr & 0x10000000u);
}

#ifdef REC_WINDOW
// Memory through the program's RAM window (mem_window), and the cycle count
// in a local (low 32 bits; SYNC writes it back). For one known game: its
// accesses are aligned, and only KSEG0/1 below 0x10000000 is plain RAM.
#undef LD
#undef ST
#undef EXIT
#undef STOP
#undef REC_FN_LOCALS
#undef CYCLES
#undef SYNC
#undef RELOAD
#undef UN_LD
#undef LD_PAIR
#undef SD_PAIR
#undef SD_REST
#undef CALL
#define REC_FN_LOCALS REC_LOCALS uint8_t *const win_ = rec_host_->window; const bool *const irqp_ = &irq_dirty; \
                   uint32_t cyc = (uint32_t)cpu.cycles; const uint32_t lim_ = (uint32_t)rec_deadline;
#define CYCLES(n) (cyc += (uint32_t)(n))
#define SYNC() ((void)(cpu.cycles += (uint32_t)(cyc - (uint32_t)cpu.cycles)))
#define RELOAD() ((void)(cyc = (uint32_t)cpu.cycles))
#define EXIT(t) do { SYNC(); cpu.pc = (t); cpu.npc = (t) + 4; return; } while (0)
#define STOP() ((int32_t)(cyc - lim_) >= 0 || *irqp_)
#define REC_PLAIN(a) __builtin_expect(((a) & 0xd0000000u) == 0x80000000u, 1)
#define REC_WIN(a) (win_ + ((a) - 0x80000000u))
#define LD(T, dst, va, size, PC, DL) do {                                   \
        uint32_t _a = (va); T _v;                                            \
        if (REC_PLAIN(_a)) _v = *(const T *)REC_WIN(_a);                      \
        else { uint8_t *_p = REC_TLBC(_a, rd);                               \
            if ((_a & 0xc0000000u) != 0x80000000u && _p && !(_a & (size - 1))) _v = *(const T *)_p; \
            else { SYNC(); _v = (T)rec_load(_a, size, PC, DL); RELOAD(); if (cpu_exc) return; } } \
        dst;                                                                 \
    } while (0)
#define ST(T, val, va, size, PC, DL) do {                                   \
        uint32_t _a = (va); T _v = (T)(val);                                 \
        if (REC_PLAIN(_a) && (_a & 0x1fffffffu) - 0x08000000u >= REC_CODE_BYTES) *(T *)REC_WIN(_a) = _v; \
        else { SYNC(); rec_store(_a, (uint64_t)_v, size, PC, DL); RELOAD(); if (cpu_exc) return; } \
    } while (0)
// A call enters the function from here when the dispatcher would do just that: no
// interrupt to look at, time left, the table valid. The same afterwards, when the
// function came back to where it was called from. The state is left as the
// dispatcher leaves it.
extern int rec_depth_;
#define REC_GO() (!STOP() && *rec_host_->map_gen == *rec_host_->code_gen)
#define REC_AT(t) (cpu.pc = (t), cpu.npc = (t) + 4, cpu.cur_pc = (t), cpu.in_delay = false)
#define CALL(t, ret, L) do {                                                \
        uint32_t _to = (t), _i = (_to - 0x88000000u) >> 2; rec_fn_t _f;      \
        if (!REC_GO() || _i >= REC_CODE_BYTES / 4 || (_to & 3) || rec_depth_ >= 32 || !(_f = (*rec_host_->map)[_i])) EXIT(_to); \
        SYNC(); REC_AT(_to);                                                 \
        rec_depth_++; _f(); rec_depth_--;                                    \
        RELOAD();                                                            \
        if (cpu.pc != (ret) || *rec_host_->idle || !REC_GO()) return;        \
        cpu.cur_pc = (ret); cpu.in_delay = false;                            \
        goto L;                                                              \
    } while (0)
typedef uint32_t rec_u32_u __attribute__((aligned(1), may_alias));   // as two words: gcc 6 takes 8 bytes through the stack
#define UN_LD(op, r, ea, PC, DL) do {                                       \
        uint32_t _e = (ea);                                                  \
        if ((r) == 0 && REC_PLAIN(_e)) break;       /* only touches memory: a prefetch */ \
        uint64_t _t = R[r]; SYNC(); if (!rec_##op(&_t, _e, PC, DL)) return; RELOAD(); \
        if (r) R[r] = _t;                                                    \
    } while (0)
#define LD_PAIR(r, ea, op1, off1, PC1, op2, off2, PC2) do {                 \
        uint32_t _e = (ea);                                                  \
        if (REC_PLAIN(_e)) {                                                 \
            const rec_u32_u *_p = (const rec_u32_u *)REC_WIN(_e);            \
            uint32_t _lo = _p[0], _hi = _p[1]; R[r] = (uint64_t)_hi << 32 | _lo; \
        }                                                                    \
        else {                                                               \
            uint64_t _t = R[r]; SYNC();                                      \
            if (!rec_##op1(&_t, _e + off1, PC1, false)) return;              \
            if (!rec_##op2(&_t, _e + off2, PC2, false)) return;              \
            RELOAD(); R[r] = _t;                                             \
        }                                                                    \
    } while (0)
// The first half writes all 8 bytes when they are plain RAM and the second then
// nothing; elsewhere each does its own. The address is the same in both.
#define SD_PLAIN(a) (REC_PLAIN(a) && ((a) & 0x1fffffffu) - 0x08000000u >= REC_CODE_BYTES)
#define SD_PAIR(v, x, op, off, PC, DL) do {                                 \
        uint32_t _x = (x); uint64_t _v = (v);                                \
        if (SD_PLAIN(_x)) { rec_u32_u *_p = (rec_u32_u *)REC_WIN(_x); _p[0] = (uint32_t)_v; _p[1] = (uint32_t)(_v >> 32); } \
        else { SYNC(); if (!rec_##op(_v, _x + off, PC, DL)) return; RELOAD(); } \
    } while (0)
#define SD_REST(v, x, op, off, PC, DL) do {                                 \
        uint32_t _x = (x);                                                   \
        if (!SD_PLAIN(_x)) { SYNC(); if (!rec_##op(v, _x + off, PC, DL)) return; RELOAD(); } \
    } while (0)
#endif
