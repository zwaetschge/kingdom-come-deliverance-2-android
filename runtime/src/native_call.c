/*
 * native_call.c - Guest Win64 COM calls into native vkd3d-proton (D3D12) and DXGI 1.6 objects.
 *
 * vkd3d-proton is compiled with WIDL_EXPLICIT_AGGREGATE_RETURNS, so every D3D12 struct-returning
 * COM method already takes `(this, T *ret_ptr, ...)` matching Microsoft Win64 C++ COM ABI.
 * Only float-argument D3D12 methods (ClearDepthStencilView, OMSetDepthBounds) need special dispatch.
 */
#define _GNU_SOURCE
#include "w64.h"
#include <dlfcn.h>
#include <link.h>
#include <pthread.h>
#include <string.h>

int  kcd2_native_classify(void *self, uint64_t fn);
int32_t kcd2_d3d12_create_device(void *adapter, uint32_t min_fl, const void *riid, void **out);
int32_t kcd2_d3d12_get_interface(const void *rclsid, const void *riid, void **out);
int32_t kcd2_d3d12_get_debug_interface(const void *riid, void **out);
int32_t kcd2_d3d12_serialize_root_sig(const void *desc, uint32_t ver, void **blob, void **err);
int32_t kcd2_d3d12_serialize_versioned_root_sig(const void *desc, void **blob, void **err);
int32_t kcd2_d3d12_create_root_sig_deserializer(const void *data, size_t sz, const void *riid, void **out);
int32_t kcd2_d3d12_create_versioned_root_sig_deserializer(const void *data, size_t sz, const void *riid, void **out);
int32_t kcd2_d3d12_enable_experimental_features(uint32_t n, const void *iids, void *cfgs, uint32_t *sizes);
int32_t kcd2_dxgi_create_factory(uint32_t flags, const void *riid, void **out);
void    kcd2_d3d12_refresh_ranges(void);

enum {
    NK_UNKNOWN = 0,
    NK_GENERIC = 1,
    NK_D3D12_CLEAR_DSV = 2,
    NK_D3D12_DEPTH_BOUNDS = 3,
    NK_D3D12_SET_SAMPLE_POS = 4,
    NK_GENERIC_JIT_FAST = 5,
};
#ifdef W64_LAZY_JIT
extern int w64_jit_register_fast_win64(uint64_t guest_va, uintptr_t host_fn, int with_stack_args);
#endif

/* ---- Native image ranges: own binary/libmain.so + libvkd3d-proton-d3d12*.so ---- */
#define MAX_NATIVE_RANGES 16
static struct {
    uint64_t img_lo, img_hi;
    uint64_t code_lo, code_hi;
} g_ranges[MAX_NATIVE_RANGES];
static volatile int g_nranges = 0;
static pthread_mutex_t g_range_mu = PTHREAD_MUTEX_INITIALIZER;

static int phdr_cb(struct dl_phdr_info *info, size_t size, void *data)
{
    (void)size;
    uint64_t me = (uint64_t)(uintptr_t)data;
    uint64_t lo = ~0ull, hi = 0, clo = ~0ull, chi = 0;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *p = &info->dlpi_phdr[i];
        if (p->p_type != PT_LOAD) continue;
        uint64_t a = info->dlpi_addr + p->p_vaddr, b = a + p->p_memsz;
        if (a < lo) lo = a;
        if (b > hi) hi = b;
        if (p->p_flags & PF_X) { if (a < clo) clo = a; if (b > chi) chi = b; }
    }
    if (chi == 0) return 0;
    int is_me = (me >= clo && me < chi);
    int is_vkd3d = info->dlpi_name && strstr(info->dlpi_name, "vkd3d-proton") != NULL;
    if ((is_me || is_vkd3d) && g_nranges < MAX_NATIVE_RANGES) {
        for (int i = 0; i < g_nranges; i++) {
            if (g_ranges[i].code_lo == clo && g_ranges[i].code_hi == chi) return 0;
        }
        int idx = g_nranges;
        g_ranges[idx].img_lo = lo;
        g_ranges[idx].img_hi = hi;
        g_ranges[idx].code_lo = clo;
        g_ranges[idx].code_hi = chi;
        __atomic_store_n(&g_nranges, idx + 1, __ATOMIC_RELEASE);
        w64_log("[native] tracked image %s code=%#llx..%#llx",
                (info->dlpi_name && info->dlpi_name[0]) ? info->dlpi_name : "<self>",
                (unsigned long long)clo, (unsigned long long)chi);
    }
    return 0;
}

void kcd2_d3d12_refresh_ranges(void)
{
    pthread_mutex_lock(&g_range_mu);
    dl_iterate_phdr(phdr_cb, (void *)(uintptr_t)&kcd2_d3d12_refresh_ranges);
    pthread_mutex_unlock(&g_range_mu);
}

int w64_native_code(uint64_t va)
{
    int n = __atomic_load_n(&g_nranges, __ATOMIC_ACQUIRE);
    if (__builtin_expect(n == 0, 0)) {
        kcd2_d3d12_refresh_ranges();
        n = __atomic_load_n(&g_nranges, __ATOMIC_ACQUIRE);
    }
    for (int i = 0; i < n; i++) {
        if (va >= g_ranges[i].code_lo && va < g_ranges[i].code_hi) return 1;
    }
    return 0;
}

int w64_native_image(uint64_t va)
{
    int n = __atomic_load_n(&g_nranges, __ATOMIC_ACQUIRE);
    if (__builtin_expect(n == 0, 0)) {
        kcd2_d3d12_refresh_ranges();
        n = __atomic_load_n(&g_nranges, __ATOMIC_ACQUIRE);
    }
    for (int i = 0; i < n; i++) {
        if (va >= g_ranges[i].img_lo && va < g_ranges[i].img_hi) return 1;
    }
    return 0;
}

/* ---- method address -> kind cache ---- */
#define KBITS 14
static struct { uint64_t key; int kind; } g_kinds[1 << KBITS];
static pthread_mutex_t g_kmu = PTHREAD_MUTEX_INITIALIZER;
static __thread struct { uint64_t fn; int kind; } t_kcache[64];

static int kind_of(CPU *c, uint64_t fn)
{
    uint32_t ci = (uint32_t)((fn >> 4) ^ (fn >> 10)) & 63u;
    if (__builtin_expect(t_kcache[ci].fn == fn, 1)) return t_kcache[ci].kind;
    uint32_t h = (uint32_t)((fn * 0x9E3779B97F4A7C15ull) >> (64 - KBITS));
    for (uint32_t k = 0; k < (1u << KBITS); k++, h = (h + 1) & ((1u << KBITS) - 1)) {
        uint64_t key = __atomic_load_n(&g_kinds[h].key, __ATOMIC_ACQUIRE);
        if (key == fn) {
            int kd = g_kinds[h].kind;
            t_kcache[ci].fn = fn;
            t_kcache[ci].kind = kd;
            return kd;
        }
        if (!key) break;
    }
    int kind = NK_GENERIC;
    void *self = (void *)(uintptr_t)c->rcx;
    if (self && c->rcx > 0x10000 && w64_native_image(rd64(c->rcx))) {
        kind = kcd2_native_classify(self, fn);
    }
    if (kind <= 0) kind = NK_GENERIC;
    pthread_mutex_lock(&g_kmu);
    h = (uint32_t)((fn * 0x9E3779B97F4A7C15ull) >> (64 - KBITS));
    for (uint32_t k = 0; k < (1u << KBITS); k++, h = (h + 1) & ((1u << KBITS) - 1)) {
        if (g_kinds[h].key == fn) break;
        if (!g_kinds[h].key) {
            g_kinds[h].kind = kind;
            __atomic_store_n(&g_kinds[h].key, fn, __ATOMIC_RELEASE);
            break;
        }
    }
    pthread_mutex_unlock(&g_kmu);
    t_kcache[ci].fn = fn;
    t_kcache[ci].kind = kind;
    return kind;
}

typedef uint64_t (*ncall_t)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                            uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);

/* Zero-copy fast path for hot vkd3d-proton D3D12 COM calls directly on SeCpu.r[16] (NK_GENERIC). */
int w64_native_call_fast_r(uint64_t *r, uint64_t fn)
{
    if (!w64_native_code(fn)) return 0;
    uint32_t ci = (uint32_t)((fn >> 4) ^ (fn >> 10)) & 63u;
    int kind = 0;
    if (__builtin_expect(t_kcache[ci].fn == fn, 1)) {
        kind = t_kcache[ci].kind;
    } else {
        uint32_t h = (uint32_t)((fn * 0x9E3779B97F4A7C15ull) >> (64 - KBITS));
        for (uint32_t k = 0; k < (1u << KBITS); k++, h = (h + 1) & ((1u << KBITS) - 1)) {
            uint64_t key = __atomic_load_n(&g_kinds[h].key, __ATOMIC_ACQUIRE);
            if (key == fn) { kind = g_kinds[h].kind; t_kcache[ci].fn = fn; t_kcache[ci].kind = kind; break; }
            if (!key) return 0;
        }
    }
    if (__builtin_expect(kind == NK_GENERIC || kind == NK_GENERIC_JIT_FAST, 1)) {
#ifdef W64_LAZY_JIT
        if (__builtin_expect(kind == NK_GENERIC, 0)) {
            if (w64_jit_register_fast_win64(fn, (uintptr_t)fn, 1)) {
                t_kcache[ci].kind = NK_GENERIC_JIT_FAST;
                uint32_t h = (uint32_t)((fn * 0x9E3779B97F4A7C15ull) >> (64 - KBITS));
                for (uint32_t k = 0; k < (1u << KBITS); k++, h = (h + 1) & ((1u << KBITS) - 1)) {
                    uint64_t key = __atomic_load_n(&g_kinds[h].key, __ATOMIC_ACQUIRE);
                    if (key == fn) { g_kinds[h].kind = NK_GENERIC_JIT_FAST; break; }
                    if (!key) break;
                }
            }
        }
#endif
        uint64_t sp = r[4];
        r[0] = ((ncall_t)(uintptr_t)fn)(r[1], r[2], r[8], r[9],
                                        rd64(sp + 0x28), rd64(sp + 0x30), rd64(sp + 0x38), rd64(sp + 0x40),
                                        rd64(sp + 0x48), rd64(sp + 0x50), rd64(sp + 0x58), rd64(sp + 0x60),
                                        rd64(sp + 0x68), rd64(sp + 0x70));
        r[4] += 8;
        return 1;
    }
    return 0;
}

void w64_native_call(CPU *c, uint64_t fn)
{
    int kind = kind_of(c, fn);
    switch (kind) {
    case NK_D3D12_CLEAR_DSV:
        /* void ClearDepthStencilView(this, D3D12_CPU_DESCRIPTOR_HANDLE dsv, D3D12_CLEAR_FLAGS flags,
         *                            FLOAT depth, UINT8 stencil, UINT numRects, const D3D12_RECT *pRects)
         * In Win64 ABI: rcx=this, rdx=dsv.ptr, r8=flags, xmm3=depth, [rsp+0x28]=stencil, [rsp+0x30]=numRects, [rsp+0x38]=pRects */
        ((void (*)(void *, uint64_t, uint32_t, float, uint8_t, uint32_t, const void *))(uintptr_t)fn)(
            AP(0), A(1), AU(2), c->xmm[3].f32[0], (uint8_t)A(4), AU(5), AP(6));
        break;
    case NK_D3D12_DEPTH_BOUNDS:
        /* void OMSetDepthBounds(this, FLOAT Min, FLOAT Max) */
        ((void (*)(void *, float, float))(uintptr_t)fn)(AP(0), c->xmm[1].f32[0], c->xmm[2].f32[0]);
        break;
    default:
        c->rax = ((ncall_t)(uintptr_t)fn)(A(0), A(1), A(2), A(3), A(4), A(5), A(6),
                                          A(7), A(8), A(9), A(10), A(11), A(12), A(13));
        break;
    }
    c->rsp += 8;
}

/* ---- vkd3d-proton Win64 sync handle bridge (called via dlsym from libvkd3d-proton-d3d12core.so) ---- */
uint64_t w64_sem_create(int32_t initial, int32_t max);
void     w64_sem_release(uint64_t h);
uint32_t w64_wait_objs(int n, const uint64_t *hs, int all, uint32_t ms);

__attribute__((visibility("default")))
uint64_t kcd2_vkd3d_sync_create(uint32_t initial, int type)
{
    (void)type;
    return w64_sem_create((int32_t)initial, 64);
}

__attribute__((visibility("default")))
void kcd2_vkd3d_sync_destroy(uint64_t h)
{
    if (h) w64_handle_close(h);
}

__attribute__((visibility("default")))
int kcd2_vkd3d_sync_release(uint64_t h, int type, uint32_t count)
{
    (void)type;
    if (!h) return -1;
    if (count == 0) count = 1;
    for (uint32_t i = 0; i < count; i++) w64_sem_release(h);
    return 0;
}

__attribute__((visibility("default")))
int kcd2_vkd3d_sync_acquire(uint64_t h, int type, uint32_t timeout_ms)
{
    (void)type;
    if (!h) return 0;
    return w64_wait_objs(1, &h, 0, timeout_ms) == 0 ? 1 : 0;
}

/* ---- d3d12.dll / dxgi.dll / d3d11.dll exports ---- */
static void D3D12CreateDevice_(CPU *c)
{
    int32_t hr = kcd2_d3d12_create_device(AP(0), AU(1), AP(2), (void **)AP(3));
    kcd2_d3d12_refresh_ranges();
    w64_log("[d3d12] D3D12CreateDevice(adapter=%p, fl=%#x) -> %#x dev=%p",
            AP(0), AU(1), (unsigned)hr, AP(3) ? *(void **)AP(3) : NULL);
    RET((uint32_t)hr);
}
static void D3D12GetInterface_(CPU *c)
{
    int32_t hr = kcd2_d3d12_get_interface(AP(0), AP(1), (void **)AP(2));
    kcd2_d3d12_refresh_ranges();
    RET((uint32_t)hr);
}
static void D3D12GetDebugInterface_(CPU *c)
{
    RET((uint32_t)kcd2_d3d12_get_debug_interface(AP(0), (void **)AP(1)));
}
static void D3D12SerializeRootSignature_(CPU *c)
{
    int32_t hr = kcd2_d3d12_serialize_root_sig(AP(0), AU(1), (void **)AP(2), (void **)AP(3));
    kcd2_d3d12_refresh_ranges();
    RET((uint32_t)hr);
}
static void D3D12SerializeVersionedRootSignature_(CPU *c)
{
    int32_t hr = kcd2_d3d12_serialize_versioned_root_sig(AP(0), (void **)AP(1), (void **)AP(2));
    kcd2_d3d12_refresh_ranges();
    RET((uint32_t)hr);
}
static void D3D12CreateRootSignatureDeserializer_(CPU *c)
{
    RET((uint32_t)kcd2_d3d12_create_root_sig_deserializer(AP(0), (size_t)A(1), AP(2), (void **)AP(3)));
}
static void D3D12CreateVersionedRootSignatureDeserializer_(CPU *c)
{
    RET((uint32_t)kcd2_d3d12_create_versioned_root_sig_deserializer(AP(0), (size_t)A(1), AP(2), (void **)AP(3)));
}
static void D3D12EnableExperimentalFeatures_(CPU *c)
{
    RET((uint32_t)kcd2_d3d12_enable_experimental_features(AU(0), AP(1), AP(2), (uint32_t *)AP(3)));
}
static void D3D11CreateDevice_unsupported_(CPU *c)
{
    w64_log("[d3d11] D3D11CreateDevice -> DXGI_ERROR_UNSUPPORTED (Kingdom Come: Deliverance II uses D3D12 SM6)");
    RET(0x887A0004u);
}
static void CreateDXGIFactory_(CPU *c)  { RET((uint32_t)kcd2_dxgi_create_factory(0, AP(0), (void **)AP(1))); }
static void CreateDXGIFactory2_(CPU *c) { RET((uint32_t)kcd2_dxgi_create_factory(AU(0), AP(1), (void **)AP(2))); }
static void DXGIGetDebugInterface1_(CPU *c) { RET(0x80004002u); }
static void D3DPerf_(CPU *c) { RET(0); }

static const w64_export_t d3d_exports[] = {
    { "d3d12.dll", "D3D12CreateDevice", D3D12CreateDevice_ },
    { "d3d12.dll", "#101", D3D12CreateDevice_ },
    { "d3d12.dll", "D3D12GetDebugInterface", D3D12GetDebugInterface_ },
    { "d3d12.dll", "#102", D3D12GetDebugInterface_ },
    { "d3d12.dll", "D3D12GetInterface", D3D12GetInterface_ },
    { "d3d12.dll", "D3D12SerializeRootSignature", D3D12SerializeRootSignature_ },
    { "d3d12.dll", "D3D12SerializeVersionedRootSignature", D3D12SerializeVersionedRootSignature_ },
    { "d3d12.dll", "D3D12CreateRootSignatureDeserializer", D3D12CreateRootSignatureDeserializer_ },
    { "d3d12.dll", "D3D12CreateVersionedRootSignatureDeserializer", D3D12CreateVersionedRootSignatureDeserializer_ },
    { "d3d12.dll", "D3D12EnableExperimentalFeatures", D3D12EnableExperimentalFeatures_ },
    { "d3d12core.dll", "D3D12GetInterface", D3D12GetInterface_ },
    { "d3d12core.dll", "#1", D3D12GetInterface_ },
    { "d3d11.dll", "D3D11CreateDevice", D3D11CreateDevice_unsupported_ },
    { "d3d11.dll", "D3D11CreateDeviceAndSwapChain", D3D11CreateDevice_unsupported_ },
    { "dxgi.dll", "CreateDXGIFactory", CreateDXGIFactory_ },
    { "dxgi.dll", "CreateDXGIFactory1", CreateDXGIFactory_ },
    { "dxgi.dll", "CreateDXGIFactory2", CreateDXGIFactory2_ },
    { "dxgi.dll", "DXGIGetDebugInterface1", DXGIGetDebugInterface1_ },
    { "d3d9.dll", "D3DPERF_BeginEvent", D3DPerf_ },
    { "d3d9.dll", "D3DPERF_EndEvent", D3DPerf_ },
    { 0 }
};

__attribute__((constructor(102))) static void native_call_init(void) { w64_register(d3d_exports); }

const char *hp_userdir(void) { return w64_userdir; }
