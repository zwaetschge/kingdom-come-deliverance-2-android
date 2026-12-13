/*
 * w64_jit.c - Clean-room bridge between the Win64 runtime (CPU / eh64 / HLE / vkd3d COM)
 * and the on-device Cranelift ARM64/x86-64 JIT backend (libkcd2jit.a / jit/).
 *
 * Compiled when W64_LAZY_JIT=1 (zero statically lifted game code in the APK).
 */
#ifdef W64_LAZY_JIT
#define _GNU_SOURCE
#include "w64.h"
#include "eh64.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* ---- exact C ABI matching jit/src/cpu.rs ---- */
#define SE_OK 0
#define SE_RETURN_PREDICTION_CAP64 256

typedef struct {
    uint64_t base, size;
    uint8_t *data;
    int32_t writable, _pad;
} SeRegion;

typedef struct {
    uint64_t guest_return, guest_rsp_after;
    void *host_continuation;
} SeReturnPrediction64;

typedef struct SeCpu SeCpu;
typedef int32_t (*SeDispatchFn64)(SeCpu *, uint64_t);
typedef int32_t (*SeNtFn64)(SeCpu *);
typedef int32_t (*SeCpuidFn64)(void *, uint32_t, uint32_t, uint32_t *);
typedef int32_t (*SeXgetbvFn64)(void *, uint32_t, uint64_t *);

struct SeCpu {
    uint64_t r[16];
    uint64_t rip;
    uint64_t flags;
    uint64_t defined_flags;
    uint8_t  xmm[16][16];
    SeRegion *regions;
    size_t   region_count;
    uint64_t steps;
    uint64_t step_limit;
    int32_t  error;
    int32_t  _pad0;
    SeDispatchFn64 dispatch;
    uint32_t call_depth;
    uint32_t call_limit;
    uint64_t gs_base;
    void    *platform_context;
    SeCpuidFn64  cpuid;
    SeXgetbvFn64 xgetbv;
    uint32_t last_error;
    uint32_t mxcsr;
    void    *execution_context;
    void    *safepoint;
    SeReturnPrediction64 return_predictions[SE_RETURN_PREDICTION_CAP64];
    uint32_t return_prediction_depth;
    uint32_t return_prediction_overflow;
    uint64_t return_prediction_hits;
    uint64_t return_prediction_misses;
    void    *region_gate;
    size_t  *region_count_shared;
    uint64_t fs_base;
    void    *syscall_fn;
};

_Static_assert(sizeof(SeCpu) == 6720, "SeCpu size mismatch with jit/src/cpu.rs");
_Static_assert(offsetof(SeCpu, rip) == 128, "SeCpu.rip offset mismatch");
_Static_assert(offsetof(SeCpu, xmm) == 152, "SeCpu.xmm offset mismatch");
_Static_assert(offsetof(SeCpu, dispatch) == 448, "SeCpu.dispatch offset mismatch");
_Static_assert(offsetof(SeCpu, gs_base) == 464, "SeCpu.gs_base offset mismatch");
_Static_assert(offsetof(SeCpu, mxcsr) == 500, "SeCpu.mxcsr offset mismatch");
_Static_assert(offsetof(SeCpu, fs_base) == 6704, "SeCpu.fs_base offset mismatch");

/* Rust exports from jit/src/lib.rs */
extern void w64_jit_set_eh_hook(void *eh_call_fn);
extern int32_t w64_jit_init(uint64_t image_base, const uint8_t *image_bytes, size_t image_size, const char *cache_dir);
extern int32_t w64_jit_add_image(uint64_t image_base, const uint8_t *image_bytes, size_t image_size);
extern int32_t w64_jit_call(SeCpu *c, uint64_t target);
extern int32_t w64_jit_call_raw(SeCpu *c, uint64_t target);
extern int     w64_jit_register_fast_win64(uint64_t guest_va, uintptr_t host_fn, int with_stack_args);
extern void w64_jit_stats(uint64_t *compiled_out, uint64_t *cached_out);

extern void dispatch(CPU *c, uint64_t target);
extern int w64_native_call_fast_r(uint64_t *r, uint64_t fn);

/* Direct Win64 leaf helpers (registered lazily into Dynarec CodeTable on first hit). */
extern void     w64_fast_acq_srw_excl(uint64_t p);
extern void     w64_fast_rel_srw_excl(uint64_t p);
extern void     w64_fast_acq_srw_shared(uint64_t p);
extern void     w64_fast_rel_srw_shared(uint64_t p);
extern uint32_t w64_fast_try_acq_srw_excl(uint64_t p);
extern uint32_t w64_fast_try_acq_srw_shared(uint64_t p);
extern void     w64_fast_enter_cs(uint64_t cs);
extern uint32_t w64_fast_try_enter_cs(uint64_t cs);
extern void     w64_fast_leave_cs(uint64_t cs);
extern uint32_t w64_fast_qpc(uint64_t p);
extern uint32_t w64_fast_qpf(uint64_t p);
extern uint32_t w64_fast_gtc(void);
extern uint64_t w64_fast_gtc64(void);
extern uint32_t w64_fast_tid(void);
extern uint32_t w64_fast_pid(void);
extern uint64_t w64_fast_tls_get(uint32_t i);
extern uint32_t w64_fast_tls_set(uint32_t i, uint64_t v);
static void *w64_fast_malloc(size_t n) { return malloc(n ? n : 1); }
static void *w64_fast_calloc(size_t a, size_t b) { return calloc(a ? a : 1, b ? b : 1); }
static uint64_t w64_fast_enc_dec_ptr(uint64_t p) { return p; }

static uintptr_t lookup_fast_win64_hle(const char *nm)
{
    if (!nm) return 0;
    const char *bang = strchr(nm, '!');
    if (bang) nm = bang + 1;
    static const struct { const char *name; uintptr_t fn; } tbl[] = {
        { "AcquireSRWLockExclusive",      (uintptr_t)w64_fast_acq_srw_excl },
        { "RtlAcquireSRWLockExclusive",   (uintptr_t)w64_fast_acq_srw_excl },
        { "ReleaseSRWLockExclusive",      (uintptr_t)w64_fast_rel_srw_excl },
        { "RtlReleaseSRWLockExclusive",   (uintptr_t)w64_fast_rel_srw_excl },
        { "AcquireSRWLockShared",         (uintptr_t)w64_fast_acq_srw_shared },
        { "RtlAcquireSRWLockShared",      (uintptr_t)w64_fast_acq_srw_shared },
        { "ReleaseSRWLockShared",         (uintptr_t)w64_fast_rel_srw_shared },
        { "RtlReleaseSRWLockShared",      (uintptr_t)w64_fast_rel_srw_shared },
        { "TryAcquireSRWLockExclusive",   (uintptr_t)w64_fast_try_acq_srw_excl },
        { "RtlTryAcquireSRWLockExclusive",(uintptr_t)w64_fast_try_acq_srw_excl },
        { "TryAcquireSRWLockShared",      (uintptr_t)w64_fast_try_acq_srw_shared },
        { "RtlTryAcquireSRWLockShared",   (uintptr_t)w64_fast_try_acq_srw_shared },
        { "EnterCriticalSection",         (uintptr_t)w64_fast_enter_cs },
        { "RtlEnterCriticalSection",      (uintptr_t)w64_fast_enter_cs },
        { "TryEnterCriticalSection",      (uintptr_t)w64_fast_try_enter_cs },
        { "RtlTryEnterCriticalSection",   (uintptr_t)w64_fast_try_enter_cs },
        { "LeaveCriticalSection",         (uintptr_t)w64_fast_leave_cs },
        { "RtlLeaveCriticalSection",      (uintptr_t)w64_fast_leave_cs },
        { "QueryPerformanceCounter",      (uintptr_t)w64_fast_qpc },
        { "QueryPerformanceFrequency",    (uintptr_t)w64_fast_qpf },
        { "GetTickCount",                 (uintptr_t)w64_fast_gtc },
        { "GetTickCount64",               (uintptr_t)w64_fast_gtc64 },
        { "GetCurrentThreadId",           (uintptr_t)w64_fast_tid },
        { "GetCurrentProcessId",          (uintptr_t)w64_fast_pid },
        { "TlsGetValue",                  (uintptr_t)w64_fast_tls_get },
        { "TlsSetValue",                  (uintptr_t)w64_fast_tls_set },
        { "GetLastError",                 (uintptr_t)w64_get_last_error },
        { "SetLastError",                 (uintptr_t)w64_set_last_error },
        { "EncodePointer",                (uintptr_t)w64_fast_enc_dec_ptr },
        { "DecodePointer",                (uintptr_t)w64_fast_enc_dec_ptr },
        { "memcpy",                       (uintptr_t)memcpy },
        { "memmove",                      (uintptr_t)memmove },
        { "memset",                       (uintptr_t)memset },
        { "memcmp",                       (uintptr_t)memcmp },
        { "memchr",                       (uintptr_t)memchr },
        { "strlen",                       (uintptr_t)strlen },
        { "strnlen",                      (uintptr_t)strnlen },
        { "strcmp",                       (uintptr_t)strcmp },
        { "strncmp",                      (uintptr_t)strncmp },
        { "strchr",                       (uintptr_t)strchr },
        { "malloc",                       (uintptr_t)w64_fast_malloc },
        { "calloc",                       (uintptr_t)w64_fast_calloc },
        { "realloc",                      (uintptr_t)realloc },
        { "free",                         (uintptr_t)free },
        { "sqrtf",                        (uintptr_t)(float (*)(float))sqrtf },
        { "sqrt",                         (uintptr_t)(double (*)(double))sqrt },
        { "sinf",                         (uintptr_t)(float (*)(float))sinf },
        { "sin",                          (uintptr_t)(double (*)(double))sin },
        { "cosf",                         (uintptr_t)(float (*)(float))cosf },
        { "cos",                          (uintptr_t)(double (*)(double))cos },
        { "tanf",                         (uintptr_t)(float (*)(float))tanf },
        { "tan",                          (uintptr_t)(double (*)(double))tan },
        { "asinf",                        (uintptr_t)(float (*)(float))asinf },
        { "acosf",                        (uintptr_t)(float (*)(float))acosf },
        { "atanf",                        (uintptr_t)(float (*)(float))atanf },
        { "atan2f",                       (uintptr_t)(float (*)(float, float))atan2f },
        { "atan2",                        (uintptr_t)(double (*)(double, double))atan2 },
        { "powf",                         (uintptr_t)(float (*)(float, float))powf },
        { "pow",                          (uintptr_t)(double (*)(double, double))pow },
        { "expf",                         (uintptr_t)(float (*)(float))expf },
        { "exp",                          (uintptr_t)(double (*)(double))exp },
        { "logf",                         (uintptr_t)(float (*)(float))logf },
        { "log",                          (uintptr_t)(double (*)(double))log },
        { "floorf",                       (uintptr_t)(float (*)(float))floorf },
        { "floor",                        (uintptr_t)(double (*)(double))floor },
        { "ceilf",                        (uintptr_t)(float (*)(float))ceilf },
        { "ceil",                         (uintptr_t)(double (*)(double))ceil },
        { "fmodf",                        (uintptr_t)(float (*)(float, float))fmodf },
        { "fmod",                         (uintptr_t)(double (*)(double, double))fmod },
    };
    for (size_t i = 0; i < sizeof(tbl) / sizeof(tbl[0]); i++) {
        if (strcmp(nm, tbl[i].name) == 0) return tbl[i].fn;
    }
    return 0;
}

static uint8_t g_fast_hle_checked[W64_SENT_SLOTS];

/* ---- register sync between w64 CPU and Cranelift SeCpu ---- */
static inline void sync_w64_to_se(SeCpu *sc, const CPU *c)
{
    memcpy(sc->r, &c->rax, 16 * sizeof(uint64_t));
    sc->rip = c->rip;
    uint64_t fl = 2;
    if (c->cf) fl |= 1;
    if (c->pf) fl |= 4;
    if (c->af) fl |= 16;
    if (c->zf) fl |= 64;
    if (c->sf) fl |= 128;
    if (c->of) fl |= 2048;
    sc->flags = fl;
    sc->defined_flags = 0x8D5;
    memcpy(sc->xmm, c->xmm, 16 * 16);
    sc->mxcsr = c->mxcsr ? c->mxcsr : 0x1F80u;
    sc->gs_base = (uint64_t)(uintptr_t)w64_teb;
}

static inline void sync_se_to_w64(CPU *c, const SeCpu *sc)
{
    memcpy(&c->rax, sc->r, 16 * sizeof(uint64_t));
    c->rip = sc->rip;
    uint64_t fl = sc->flags;
    c->cf = (fl & 1) != 0;
    c->pf = (fl & 4) != 0;
    c->af = (fl & 16) != 0;
    c->zf = (fl & 64) != 0;
    c->sf = (fl & 128) != 0;
    c->of = (fl & 2048) != 0;
    memcpy(c->xmm, sc->xmm, 16 * 16);
    c->mxcsr = sc->mxcsr;
}

/* Emulated CPUID: baseline x86-64 + SSE3/SSSE3/SSE4.1/POPCNT/CMPXCHG16B without SSE4.2/AVX,
 * plus per-thread APIC ID from SetThreadAffinityMask and leaf 4 multi-core topology so CryEngine
 * sees true physical core count and enables SRenderThread. */
extern __thread uint64_t w64_thread_affinity;
extern int w64_reported_cpus(void);
static int32_t se_cpuid_cb(void *ctx, uint32_t leaf, uint32_t subleaf, uint32_t *out)
{
    (void)ctx;
    out[0] = out[1] = out[2] = out[3] = 0;
    uint32_t ncpu = (uint32_t)w64_reported_cpus();
    if (ncpu < 4) ncpu = 4;
    if (ncpu > 16) ncpu = 16;
    uint32_t apic = w64_thread_affinity ? (uint32_t)__builtin_ctzll(w64_thread_affinity) : 0u;
    if (apic >= ncpu) apic %= ncpu;
    switch (leaf) {
    case 0:
        out[0] = 0x07u; /* max standard leaf = 7 (covers leaf 1, 4, 7) */
        out[1] = 0x756e6547u; /* "Genu" */
        out[3] = 0x49656e69u; /* "ineI" */
        out[2] = 0x6c65746eu; /* "ntel" */
        break;
    case 1:
        out[0] = 0x000306A9u; /* Family 6, Model 58 (Ivy Bridge), Stepping 9 */
        out[1] = (apic << 24) | (ncpu << 16) | 0x0800u;
        /* Advertise SSE3 (0), SSSE3 (9), CMPXCHG16B (13), SSE4.1 (19), POPCNT (23).
         * Keep SSE4.2 (20) and AVX (28) disabled so CRT/regex/CryEngine stay on implemented paths. */
        out[2] = (1u << 0) | (1u << 9) | (1u << 13) | (1u << 19) | (1u << 23);
        out[3] = (1u << 0) | (1u << 4) | (1u << 5) | (1u << 6) | (1u << 8) | (1u << 11)
               | (1u << 15) | (1u << 23) | (1u << 24) | (1u << 25) | (1u << 26) | (1u << 28);
        break;
    case 4:
        /* Deterministic Cache Parameters: report ncpu physical cores in EAX[31:26] = ncpu - 1 */
        if (subleaf == 0) {
            out[0] = ((ncpu - 1u) << 26) | (0u << 14) | (1u << 8) | (1u << 5) | 1u; /* L1D */
            out[1] = (7u << 22) | 63u; /* 8-way, 64B line */
            out[2] = 63u;              /* 64 sets = 32 KB */
        } else if (subleaf == 1) {
            out[0] = ((ncpu - 1u) << 26) | (0u << 14) | (1u << 8) | (1u << 5) | 2u; /* L1I */
            out[1] = (7u << 22) | 63u;
            out[2] = 63u;
        } else if (subleaf == 2) {
            out[0] = ((ncpu - 1u) << 26) | (0u << 14) | (1u << 8) | (2u << 5) | 3u; /* L2 unified */
            out[1] = (7u << 22) | 63u;
            out[2] = 1023u;            /* 512 KB */
        } else if (subleaf == 3) {
            out[0] = ((ncpu - 1u) << 26) | ((ncpu - 1u) << 14) | (1u << 8) | (3u << 5) | 3u; /* L3 shared */
            out[1] = (15u << 22) | 63u;
            out[2] = 8191u;            /* 8 MB */
        }
        break;
    case 7:
        /* Structured Extended Features: none (no AVX2/AVX-512) */
        break;
    case 0x80000000u:
        out[0] = 0x80000004u;
        break;
    case 0x80000001u:
        out[2] = 1u;
        out[3] = (1u << 29) | (1u << 20) | (1u << 11);
        break;
    case 0x80000002u:
        memcpy(out, "KCD2 Recomp CPU ", 16);
        break;
    case 0x80000003u:
        memcpy(out, "(ARM64 JIT/AOT) ", 16);
        break;
    case 0x80000004u:
        memcpy(out, "x86_64 Baseline\0", 16);
        break;
    default:
        break;
    }
    static int g_cpuid_log = 0;
    if (w64_trace && g_cpuid_log < 32) {
        g_cpuid_log++;
        w64_log("[cpuid] leaf=%#x sub=%u apic=%u -> %08x %08x %08x %08x",
                leaf, subleaf, apic, out[0], out[1], out[2], out[3]);
    }
    return 1;
}

static int32_t se_xgetbv_cb(void *ctx, uint32_t xcr, uint64_t *out)
{
    (void)ctx;
    *out = (xcr == 0) ? 0x3ull : 0ull; /* x87 + SSE */
    return 1;
}

/* Called by Cranelift JIT when a guest CALL/JMP lands outside PE images
 * (HLE sentinels 0xE5E3xxxx, DXVK native COM vtables, or return sentinel 0). */
static int32_t se_dispatch_bridge(SeCpu *sc, uint64_t target)
{
    uint64_t ret_addr = rd64(sc->r[4]);
    if (__builtin_expect(w64_native_call_fast_r(sc->r, target), 1)) {
        sc->rip = ret_addr;
        return SE_OK;
    }
    if (W64_IS_SENTINEL(target)) {
        uint64_t slot = (target - HLE_BASE) / HLE_STRIDE;
        if (slot < W64_SENT_SLOTS && !__atomic_load_n(&g_fast_hle_checked[slot], __ATOMIC_RELAXED)) {
            __atomic_store_n(&g_fast_hle_checked[slot], 1, __ATOMIC_RELAXED);
            uintptr_t fn = lookup_fast_win64_hle(w64_hostfn_name(target));
            if (fn) w64_jit_register_fast_win64(target, fn, 0);
        }
    }
    CPU *c = (CPU *)sc->execution_context;
    if (!c) c = w64_cpu();
    sync_se_to_w64(c, sc);
    dispatch(c, target);
    sync_w64_to_se(sc, c);
    sc->rip = ret_addr;
    return SE_OK;
}

/* C++ EH3/EH4 landing-pad wrapper invoked by Cranelift JIT ONLY for functions whose .pdata
 * unwind info has UNW_FLAG_EHANDLER or UNW_FLAG_UHANDLER (~3% of functions). */
static int32_t w64_jit_eh_call(SeCpu *sc, uint64_t func_va, SeNtFn64 func)
{
    es3_ehframe_t ef;
    jmp_buf jb;
    uint32_t saved_depth = sc->call_depth;
    uint64_t resume_pc = 0;
    es3_eh_push(&ef, func_va, &jb);
    for (;;) {
        if (_setjmp(jb) == 0) {
            int32_t rc = resume_pc ? w64_jit_call_raw(sc, resume_pc) : func(sc);
            es3_eh_pop(&ef);
            return rc;
        }
        /* es3_eh_throw caught an exception in func_va and unwound w64 CPU *c! */
        CPU *c = (CPU *)sc->execution_context;
        if (!c) c = w64_cpu();
        sc->call_depth = saved_depth;
        sc->error = SE_OK;
        sync_w64_to_se(sc, c);
        resume_pc = ef.resume;
    }
}

static int g_jit_ready;

int w64_jit_setup(const char *userdir)
{
    if (g_nmods <= 0) return -1;
    char cdir[1200];
    snprintf(cdir, sizeof cdir, "%s/jit_cache", userdir && *userdir ? userdir : ".");
    mkdir(cdir, 0777);
    w64_jit_set_eh_hook((void *)(uintptr_t)w64_jit_eh_call);
    if (w64_jit_init(g_mods[0].base, (const uint8_t *)(uintptr_t)g_mods[0].base,
                     (size_t)g_mods[0].size, cdir) != 0) {
        w64_log("[jit] w64_jit_init failed");
        return -1;
    }
    for (int i = 1; i < g_nmods; i++) {
        if (w64_jit_add_image(g_mods[i].base, (const uint8_t *)(uintptr_t)g_mods[i].base,
                              (size_t)g_mods[i].size) != 0) {
            w64_log("[jit] w64_jit_add_image failed for %s", g_mods[i].spec->name);
            return -1;
        }
    }
    uint64_t comp = 0, cached = 0;
    w64_jit_stats(&comp, &cached);
    w64_log("[jit] Lazy JIT ready (%d PE images, %llu cached functions from %s)",
            g_nmods, (unsigned long long)cached, cdir);
    g_jit_ready = 1;
    return 0;
}

static __thread SeCpu *t_secpu;
static __thread SeCpu *t_active_secpu;

typedef struct w64_sj_frame {
    struct w64_sj_frame *prev;
    jmp_buf jb;
    es3_ehframe_t *saved_eh;
    uint64_t resume_pc;
} w64_sj_frame_t;
static __thread w64_sj_frame_t *t_sj_frame;

int w64_jit_longjmp(CPU *c, uint64_t target_rip)
{
    (void)c;
    if (!t_sj_frame) return 0;
    t_sj_frame->resume_pc = target_rip;
    _longjmp(t_sj_frame->jb, 1);
    return 1;
}

void w64_jit_sync_fault(CPU *c)
{
    if (c && t_active_secpu) sync_se_to_w64(c, t_active_secpu);
}

int w64_jit_dispatch(CPU *c, uint64_t target)
{
    if (!g_jit_ready) return 0;
    SeCpu *sc = t_secpu;
    SeCpu *volatile prev_active = t_active_secpu;
    int nested = (sc != NULL);
    SeCpu local_sc;
    if (!sc) {
        sc = calloc(1, sizeof(SeCpu));
        t_secpu = sc;
    } else {
        /* Nested host->guest callback (e.g. WndProc, TLS callback, catch funclet):
         * use a fresh frame-local SeCpu so outer SeCpu call_depth/error stay intact. */
        memset(&local_sc, 0, sizeof local_sc);
        sc = &local_sc;
    }
    SeCpu *volatile sc_v = sc;
    CPU *volatile c_v = c;
    volatile uint64_t entry_ret = c->rsp ? rd64(c->rsp) : 0;

    sc->dispatch = se_dispatch_bridge;
    sc->cpuid = se_cpuid_cb;
    sc->xgetbv = se_xgetbv_cb;
    sc->call_limit = 16384;
    sc->step_limit = UINT64_MAX;
    sc->error = SE_OK;
    sc->execution_context = c;
    sync_w64_to_se(sc, c);
    t_active_secpu = sc;

    w64_sj_frame_t sj;
    sj.prev = t_sj_frame;
    sj.saved_eh = es3_eh_get_top();
    sj.resume_pc = 0;
    t_sj_frame = &sj;

    int32_t rc;
    if (_setjmp(sj.jb) == 0) {
        rc = w64_jit_call(sc_v, target);
    } else {
        /* Guest longjmp() unwound across host/JIT stack frames: restore EH top,
         * sync restored Win64 regs into SeCpu, and resume guest execution cleanly
         * (including stepping back up guest callers on RET until entry_ret). */
        es3_eh_set_top(sj.saved_eh);
        sc_v->call_depth = 0;
        sc_v->error = SE_OK;
        sc_v->return_prediction_depth = 0;
        sync_w64_to_se(sc_v, c_v);
        t_active_secpu = sc_v;
        uint64_t next_pc = sj.resume_pc;
        rc = SE_OK;
        while (rc == SE_OK && next_pc != entry_ret && next_pc != 0) {
            rc = w64_jit_call_raw(sc_v, next_pc);
            next_pc = sc_v->rip;
        }
    }

    t_sj_frame = sj.prev;
    t_active_secpu = prev_active;
    sync_se_to_w64(c_v, sc_v);
    (void)nested;
    if (rc != SE_OK) {
        w64_fatal(c_v, "[jit] execution error rc=%d err=%d target=%#llx rip=%#llx",
                  rc, sc_v->error, (unsigned long long)target, (unsigned long long)sc_v->rip);
    }
    return 1;
}
#endif /* W64_LAZY_JIT */
