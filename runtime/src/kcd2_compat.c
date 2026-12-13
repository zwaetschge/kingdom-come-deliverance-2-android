/*
 * kcd2_compat.c - Additional Win64 / UCRT / MSVCP140 / BugSplat / PROS / Aftermath / XeSS /
 * FidelityFX / Ansel / WLDAP32 / AVIFIL32 / RstrtMgr / GDI stubs for Kingdom Come: Deliverance II.
 */
#define _GNU_SOURCE
#include "w64.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fnmatch.h>
#include <malloc.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static void ret0_(CPU *c)   { RET(0); }
static void ret1_(CPU *c)   { RET(1); }
static void retv_(CPU *c)   { RETV(); }
static void ret_neg1_(CPU *c) { RET((uint64_t)-1); }
static void ret_enotimpl_(CPU *c) { RET(0x80004001u); } /* E_NOTIMPL */
static void ret_aftermath_unsup_(CPU *c) { RET(0xBAD00001u); } /* GFSDK_Aftermath_Result_Fail */

#define FF(i) (c->xmm[(i)].f32[0])
#define FD(i) (c->xmm[(i)].f64[0])
extern void w64_shutdown(int code);

/* ---- UCRT math / convert / string / time / stdio additions ---- */
static void crt_itoa_(CPU *c)
{
    int32_t v = AI(0); char *buf = (char *)AP(1); int radix = AI(2);
    if (!buf) RET(0);
    if (radix == 16) snprintf(buf, 32, "%x", (unsigned)v);
    else if (radix == 8) snprintf(buf, 32, "%o", (unsigned)v);
    else snprintf(buf, 32, "%d", v);
    RET(A(1));
}
static void crt_ultoa_(CPU *c)
{
    uint32_t v = AU(0); char *buf = (char *)AP(1); int radix = AI(2);
    if (!buf) RET(0);
    if (radix == 16) snprintf(buf, 32, "%x", v);
    else if (radix == 8) snprintf(buf, 32, "%o", v);
    else snprintf(buf, 32, "%u", v);
    RET(A(1));
}
static void crt_ui64toa_(CPU *c)
{
    uint64_t v = A(0); char *buf = (char *)AP(1); int radix = AI(2);
    if (!buf) RET(0);
    if (radix == 16) snprintf(buf, 64, "%llx", (unsigned long long)v);
    else if (radix == 8) snprintf(buf, 64, "%llo", (unsigned long long)v);
    else snprintf(buf, 64, "%llu", (unsigned long long)v);
    RET(A(1));
}
static void crt_ftime64_(CPU *c)
{
    /* struct __timeb64 { int64_t time; uint16_t millitm; int16_t timezone; int16_t dstflag; (pad 2) } */
    uint64_t p = A(0);
    if (p) {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        wr64(p + 0, (uint64_t)ts.tv_sec);
        wr16(p + 8, (uint16_t)(ts.tv_nsec / 1000000L));
        wr16(p + 10, 0);
        wr16(p + 12, 0);
    }
    RETV();
}
static void crt_atol_(CPU *c)
{
    const char *s = AS(0);
    RET((uint32_t)(int32_t)(s ? strtol(s, NULL, 10) : 0));
}
static void crt_strtol_l_(CPU *c)  { char *e = NULL; long v = strtol(AS(0), &e, AI(2)); if (A(1)) wr64(A(1), (uint64_t)(uintptr_t)e); RET((uint64_t)v); }
static void crt_strtoull_(CPU *c)  { char *e = NULL; unsigned long long v = strtoull(AS(0), &e, AI(2)); if (A(1)) wr64(A(1), (uint64_t)(uintptr_t)e); RET(v); }
static void crt_strtoi64_(CPU *c)  { char *e = NULL; long long v = strtoll(AS(0), &e, AI(2)); if (A(1)) wr64(A(1), (uint64_t)(uintptr_t)e); RET((uint64_t)v); }
static void crt_strtof_l_(CPU *c)  { char *e = NULL; float v = strtof(AS(0), &e); if (A(1)) wr64(A(1), (uint64_t)(uintptr_t)e); RETF(v); }
static void crt_strtod_l_(CPU *c)  { char *e = NULL; double v = strtod(AS(0), &e); if (A(1)) wr64(A(1), (uint64_t)(uintptr_t)e); RETD(v); }
static void crt_mbstowcs_(CPU *c)
{
    uint16_t *dst = (uint16_t *)AP(0);
    const char *src = AS(1);
    size_t maxc = (size_t)A(2), i = 0;
    if (!src) RET(0);
    while (src[i] && (!dst || i < maxc)) {
        if (dst) dst[i] = (uint8_t)src[i];
        i++;
    }
    if (dst && i < maxc) dst[i] = 0;
    RET(i);
}
static void crt_rint_(CPU *c)      { RETD(rint(FD(0))); }
static void crt_copysign_(CPU *c)  { RETD(copysign(FD(0), FD(1))); }
static void crt_copysignf_(CPU *c) { RETF(copysignf(FF(0), FF(1))); }
static void crt_fminf_(CPU *c)     { RETF(fminf(FF(0), FF(1))); }
static void crt_fmaxf_(CPU *c)     { RETF(fmaxf(FF(0), FF(1))); }
static void crt_cbrtf_(CPU *c)     { RETF(cbrtf(FF(0))); }
static void crt_sinh_(CPU *c)      { RETD(sinh(FD(0))); }
static void crt_asinh_(CPU *c)     { RETD(asinh(FD(0))); }
static void crt_fdsign_(CPU *c)    { RET(signbit(FF(0)) ? 1 : 0); }
static void crt_rand_s_(CPU *c)    { if (A(0)) wr32(A(0), (uint32_t)rand()); RET(0); }
static void crt_mkgmtime64_(CPU *c)
{
    struct tm *t = (struct tm *)AP(0);
    if (!t) RET((uint64_t)-1);
    struct tm copy = *t;
    RET((uint64_t)timegm(&copy));
}
static void crt_wcscpy_(CPU *c)
{
    uint16_t *d = (uint16_t *)AP(0); const uint16_t *s = (const uint16_t *)AP(1);
    if (d && s) { size_t i = 0; do { d[i] = s[i]; } while (s[i++]); }
    RET(A(0));
}
static void crt_strcpy_(CPU *c) { if (A(0) && A(1)) strcpy((char *)AP(0), AS(1)); RET(A(0)); }
static void crt_wcslen_(CPU *c)
{
    const uint16_t *s = (const uint16_t *)AP(0);
    size_t n = 0; if (s) while (s[n]) n++;
    RET(n);
}
static void crt_wcsnlen_(CPU *c)
{
    const uint16_t *s = (const uint16_t *)AP(0);
    size_t m = (size_t)A(1), n = 0;
    if (s) while (n < m && s[n]) n++;
    RET(n);
}
static void crt_wcscmp_(CPU *c)
{
    const uint16_t *a = (const uint16_t *)AP(0), *b = (const uint16_t *)AP(1);
    if (!a || !b) RET(a == b ? 0 : (a ? 1 : (uint32_t)-1));
    while (*a && *a == *b) { a++; b++; }
    RET((uint32_t)((int)*a - (int)*b));
}
static void crt_wcsdup_(CPU *c)
{
    const uint16_t *s = (const uint16_t *)AP(0);
    if (!s) RET(0);
    size_t n = 0; while (s[n]) n++;
    uint16_t *p = malloc((n + 1) * 2);
    if (p) memcpy(p, s, (n + 1) * 2);
    RET((uint64_t)(uintptr_t)p);
}
static void crt_isupper_(CPU *c) { RET(isupper(AI(0) & 0xFF) ? 1 : 0); }
static void crt_mbsnbcmp_(CPU *c) { RET((uint32_t)strncmp(AS(0) ? AS(0) : "", AS(1) ? AS(1) : "", (size_t)A(2))); }
static void crt_mbspbrk_(CPU *c)  { RET((uint64_t)(uintptr_t)(A(0) && A(1) ? strpbrk(AS(0), AS(1)) : NULL)); }
static void crt_Exit_(CPU *c) { w64_shutdown(AI(0)); }
static uint64_t g_empty_wenv = 0;
static void crt_p_wenviron_(CPU *c) { RET((uint64_t)(uintptr_t)&g_empty_wenv); }
static void crt_wgetenv_(CPU *c) { (void)c; RET(0); }
static void crt_fullpath_(CPU *c)
{
    char *buf = (char *)AP(0); const char *rel = AS(1); size_t sz = (size_t)A(2);
    if (!rel) RET(0);
    if (!buf) { buf = malloc(1024); sz = 1024; }
    snprintf(buf, sz, "%s", rel);
    RET((uint64_t)(uintptr_t)buf);
}
static void crt_wfullpath_(CPU *c)
{
    uint16_t *buf = (uint16_t *)AP(0); const uint16_t *rel = (const uint16_t *)AP(1); size_t sz = (size_t)A(2);
    if (!rel) RET(0);
    size_t n = 0; while (rel[n]) n++;
    if (!buf) { buf = malloc((n + 1) * 2); sz = n + 1; }
    size_t cp = n < sz - 1 ? n : sz - 1;
    memcpy(buf, rel, cp * 2); buf[cp] = 0;
    RET((uint64_t)(uintptr_t)buf);
}
extern w64_fn w64_find(const char *dll, const char *name);
extern uint64_t w64_create_thread_ex(uint64_t start, uint64_t param, uint32_t flags, uint32_t *tid_out);

static void crt_beginthreadex_(CPU *c)
{
    /* Delegate to kernel32 CreateThread */
    w64_fn ct = w64_find("kernel32.dll", "CreateThread");
    if (!ct) RET(0);
    /* _beginthreadex(sec, stacksz, start, arg, flags, tid_out) -> identical args to CreateThread! */
    ct(c);
}
static void crt_beginthread_(CPU *c)
{
    /* _beginthread(start, stacksz, arglist) -> returns handle or -1 on error */
    uint64_t h = w64_create_thread_ex(A(0), A(2), 0, NULL);
    RET(h ? h : ~(uint64_t)0);
}
static void u32_RegisterDeviceNotificationA_(CPU *c) { RET(0xDE71CEull); }
static void crt_strtoul_(CPU *c)   { const char *s = AS(0); char *e = NULL; unsigned long v = strtoul(s ? s : "", &e, AI(2)); if (A(1)) wr64(A(1), (uint64_t)(uintptr_t)e); RET((uint32_t)v); }
static void crt_strtof_(CPU *c)    { const char *s = AS(0); char *e = NULL; float v = strtof(s ? s : "", &e); if (A(1)) wr64(A(1), (uint64_t)(uintptr_t)e); RETF(v); }
static void crt_strtod_(CPU *c)    { const char *s = AS(0); char *e = NULL; double v = strtod(s ? s : "", &e); if (A(1)) wr64(A(1), (uint64_t)(uintptr_t)e); RETD(v); }
static void crt_endthreadex_(CPU *c)
{
    w64_fn et = w64_find("kernel32.dll", "ExitThread");
    if (et) { et(c); return; }
    pthread_exit((void *)(uintptr_t)AU(0));
}
static int g_sys_nerr = 134;
static const char *g_sys_errlist[4] = { "Success", "EPERM", "ENOENT", "ESRCH" };
static void crt_sys_nerr_(CPU *c)    { RET((uint64_t)(uintptr_t)&g_sys_nerr); }
static void crt_sys_errlist_(CPU *c) { RET((uint64_t)(uintptr_t)g_sys_errlist); }
static void msvcp_Query_perf_frequency_(CPU *c) { RET(10000000ULL); }
static void msvcp_Query_perf_counter_(CPU *c)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    RET((uint64_t)ts.tv_sec * 10000000ULL + (uint64_t)ts.tv_nsec / 100ULL);
}
static void msvcp_Xtime_get_ticks_(CPU *c)
{
    /* MSVC MSVCP140 _Xtime_get_ticks returns 100-ns ticks since 1970-01-01 (Unix epoch),
     * NOT Windows FILETIME 1601 epoch! Adding 11644473600s overflows int64_t nanoseconds
     * in std::this_thread::sleep_for / condition_variable::wait_for, causing 100% CPU spins. */
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    RET((uint64_t)ts.tv_sec * 10000000ULL + (uint64_t)ts.tv_nsec / 100ULL);
}
static void crt_uncaught_exc_(CPU *c){ RET(0); }

/* ---- KERNEL32 / USER32 / WS2_32 / SETUPAPI / PDH / CRYPT32 / WINHTTP additions ---- */
static uint64_t g_luid_seq = 0x1000;
static void adv_AllocateLocallyUniqueId_(CPU *c)
{
    uint64_t v = __sync_add_and_fetch(&g_luid_seq, 1);
    if (A(0)) wr64(A(0), v);
    RET(1);
}
static void psapi_EnumProcesses_(CPU *c)
{
    if (A(0) && AU(1) >= 4) wr32(A(0), (uint32_t)getpid());
    if (A(2)) wr32(A(2), AU(1) >= 4 ? 4 : 0);
    RET(1);
}
static void psapi_EnumProcessModules_(CPU *c)
{
    if (A(1) && AU(2) >= 8) wr64(A(1), w64_image_base ? w64_image_base : 0x140000000ULL);
    if (A(3)) wr32(A(3), 8);
    RET(1);
}
static void psapi_GetModuleFileNameExW_(CPU *c)
{
    uint16_t *dst = (uint16_t *)AP(2); uint32_t cap = AU(3);
    const char *s = "C:\\Game\\Bin\\Win64MasterMasterSteamPGO\\KingdomCome.exe";
    if (!dst || !cap) RET(0);
    uint32_t i = 0; for (; i + 1 < cap && s[i]; i++) dst[i] = (uint16_t)(uint8_t)s[i];
    dst[i] = 0; RET(i);
}
static void psapi_GetModuleBaseNameW_(CPU *c)
{
    uint16_t *dst = (uint16_t *)AP(2); uint32_t cap = AU(3);
    const char *s = "KingdomCome.exe";
    if (!dst || !cap) RET(0);
    uint32_t i = 0; for (; i + 1 < cap && s[i]; i++) dst[i] = (uint16_t)(uint8_t)s[i];
    dst[i] = 0; RET(i);
}
static void psapi_GetModuleInformation_(CPU *c)
{
    uint64_t mod = A(1); uint64_t info = A(2); uint32_t cb = AU(3);
    if (info && cb >= 24) {
        uint64_t base = mod ? mod : (w64_image_base ? w64_image_base : 0x140000000ULL);
        wr64(info + 0, base);
        wr32(info + 8, 0x0e000000u);
        wr32(info + 12, 0);
        wr64(info + 16, base);
    }
    RET(1);
}
static void k32_GetHandleInformation_(CPU *c) { if (A(1)) wr32(A(1), 0); RET(1); }
static void k32_SetThreadStackGuarantee_(CPU *c) { if (A(0)) wr32(A(0), 65536); RET(1); }
static void k32_VirtualQueryEx_(CPU *c)
{
    w64_fn vq = w64_find("kernel32.dll", "VirtualQuery");
    if (!vq) RET(0);
    /* Shift args: (hProc, addr, mbi, len) -> (addr, mbi, len) */
    uint64_t a1 = A(1), a2 = A(2), a3 = A(3);
    c->rcx = a1; c->rdx = a2; c->r8 = a3;
    vq(c);
}
static void u32_CreateIconIndirect_(CPU *c) { RET(0x5001); }
static void gdi_CreateBitmap_(CPU *c)       { RET(0x6001); }
static void gdi_CreatePen_(CPU *c)          { RET(0x6002); }
static void gdi_CreateFontW_(CPU *c)        { RET(0x6003); }
static void gdi_CreateDIBSection_(CPU *c)
{
    uint64_t bi = A(1);
    uint64_t ppv = A(3);
    if (ppv) {
        int32_t w = bi ? (int32_t)rd32(bi + 4) : 64;
        int32_t h = bi ? (int32_t)rd32(bi + 8) : 64;
        if (w < 1) w = 64;
        if (h < 0) h = -h;
        if (h < 1) h = 64;
        void *pix = calloc((size_t)w * (size_t)h, 4);
        wr64(ppv, (uint64_t)(uintptr_t)pix);
    }
    RET(0x6004);
}

/* ---- EOSSDK-Win64-Shipping.dll offline stubs ---- */
static uint64_t g_eos_dummy_handle = 0xE0500001ull;
static void eos_ok_(CPU *c) { RET(0); } /* EOS_Success */
static void eos_handle_(CPU *c) { RET(g_eos_dummy_handle); }
static void eos_notsupported_(CPU *c) { RET(21); } /* EOS_NotConfigured / offline */
static void eos_result_str_(CPU *c) { RET((uint64_t)(uintptr_t)"EOS_Success"); }

/* Generic fallback for unregistered optional SDK / MSVCP140 / WLDAP32 / AVIFIL32 symbols */
static void kcd2_generic_ret0_(CPU *c) { RET(0); }
static void kcd2_generic_this_(CPU *c) { RET(A(0)); } /* returns `this` for ctor / std::ostream operator<< chains */
static void kcd2_ret_err1_(CPU *c)     { RET(1); }
static void kcd2_ret_err5_(CPU *c)     { RET(5); }

w64_fn kcd2_dynamic_fallback(const char *dll, const char *name)
{
    if (!dll || !name) return NULL;
    if (strncasecmp(dll, "BugSplat", 8) == 0) {
        if (strncmp(name, "??0", 3) == 0) return kcd2_generic_this_;
        return kcd2_generic_ret0_;
    }
    if (strncasecmp(dll, "pros.sdk", 8) == 0) return kcd2_generic_ret0_;
    if (strncasecmp(dll, "GFSDK_Aftermath", 15) == 0) return ret_aftermath_unsup_;
    if (strncasecmp(dll, "AnselSDK", 8) == 0) return kcd2_generic_ret0_;
    if (strncasecmp(dll, "libxess", 7) == 0) return kcd2_ret_err1_; /* XESS_RESULT_ERROR_UNSUPPORTED_DEVICE */
    if (strncasecmp(dll, "amd_fidelityfx", 14) == 0) return kcd2_ret_err5_; /* FFX_API_RETURN_NO_PROVIDER */
    if (strncasecmp(dll, "WLDAP32", 7) == 0) return kcd2_generic_ret0_;
    if (strncasecmp(dll, "AVIFIL32", 8) == 0) return ret_enotimpl_;
    if (strncasecmp(dll, "RstrtMgr", 8) == 0) {
        if (!strcmp(name, "RmStartSession")) return kcd2_ret_err5_; /* ERROR_ACCESS_DENIED */
        return kcd2_generic_ret0_;
    }
    if (strncasecmp(dll, "WININET", 7) == 0) return kcd2_generic_ret0_;
    if (strncasecmp(dll, "GameInput", 9) == 0) return ret_enotimpl_;
    if (strncasecmp(dll, "EOSSDK", 6) == 0) {
        if (strstr(name, "Create") || (strstr(name, "Get") && strstr(name, "Interface"))) return eos_handle_;
        if (strstr(name, "ToString")) return eos_result_str_;
        return eos_ok_;
    }
    if (strncasecmp(dll, "DirectML", 8) == 0) return ret_enotimpl_;
    if (strncasecmp(dll, "ProResToolbox", 13) == 0) return ret0_;
    if (strncasecmp(dll, "MF", 2) == 0) return ret_enotimpl_;
    if (strncasecmp(dll, "dbghelp", 7) == 0) return ret0_;
    if (strncasecmp(dll, "pdh", 3) == 0) return ret_enotimpl_;
    if (strncasecmp(dll, "tbs", 3) == 0) return ret_enotimpl_;
    if (strncasecmp(dll, "PROPSYS", 7) == 0) return ret_enotimpl_;
    if (strncasecmp(dll, "WINHTTP", 7) == 0) return ret0_;
    if (strncasecmp(dll, "CRYPT32", 7) == 0) return ret0_;
    if (strncasecmp(dll, "MSVCP140", 8) == 0) {
        if (strncmp(name, "??6", 3) == 0) return kcd2_generic_this_; /* operator<< returns *this */
        return kcd2_generic_ret0_;
    }
    return NULL;
}

static void psapi_GetModuleBaseNameA_(CPU *c)
{
    char *dst = (char *)AP(2); uint32_t cap = AU(3);
    const char *s = "KingdomCome.exe";
    if (!dst || !cap) RET(0);
    size_t n = strlen(s); if (n >= cap) n = cap - 1;
    memcpy(dst, s, n); dst[n] = 0; RET(n);
}
static void psapi_GetPerformanceInfo_(CPU *c)
{
    uint64_t p = A(0); uint32_t cb = AU(1);
    if (p && cb >= 104) {
        memset(AP(0), 0, cb);
        wr32(p + 0, cb);
        wr64(p + 24, 4ULL << 20);  /* PhysicalTotal (4M pages = 16 GB) */
        wr64(p + 32, 3ULL << 20);  /* PhysicalAvailable */
        wr64(p + 80, 4096);        /* PageSize */
    }
    RET(1);
}
static void shlwapi_PathStripToRootA_(CPU *c)
{
    char *p = (char *)AP(0);
    if (!p || !*p) RET(0);
    if (p[1] == ':' && (p[2] == '\\' || p[2] == '/')) { p[3] = 0; RET(1); }
    RET(0);
}
static void shlwapi_PathIsRelativeA_(CPU *c)
{
    const char *p = AS(0);
    if (!p || !*p) RET(1);
    if (p[0] == '\\' || p[0] == '/' || (p[0] && p[1] == ':')) RET(0);
    RET(1);
}
static void shlwapi_StrDupW_(CPU *c)
{
    const uint16_t *s = (const uint16_t *)AP(0);
    if (!s) RET(0);
    size_t n = 0; while (s[n]) n++;
    uint16_t *d = malloc((n + 1) * 2);
    if (d) memcpy(d, s, (n + 1) * 2);
    RET((uint64_t)(uintptr_t)d);
}
static void shlwapi_StrStrIA_(CPU *c)
{
    const char *h = AS(0), *n = AS(1);
    if (!h || !n) RET(0);
    if (!*n) RET(A(0));
    size_t nl = strlen(n);
    for (const char *p = h; *p; p++) {
        if (!strncasecmp(p, n, nl)) RET((uint64_t)(uintptr_t)p);
    }
    RET(0);
}
static void shlwapi_PathFileExistsA_(CPU *c)
{
    const char *in = AS(0);
    if (!in || !*in) RET(0);
    char hp[1024];
    w64_host_path(in, hp, sizeof hp);
    struct stat st;
    RET(stat(hp, &st) == 0 ? 1 : 0);
}

/* ---- UCRT _wstat32 & _findfirst64 / _findnext64 / _findclose ---- */
static void crt_wstat32_(CPU *c)
{
    const uint16_t *wp = (const uint16_t *)AP(0);
    uint8_t *out = (uint8_t *)AP(1);
    if (!wp || !out) { errno = EINVAL; RET((uint64_t)-1); }
    char *u = w16_to_utf8(wp, -1);
    char hp[1024];
    w64_host_path(u, hp, sizeof hp);
    free(u);
    struct stat st;
    if (stat(hp, &st) != 0) RET((uint64_t)-1);
    memset(out, 0, 36);
    uint16_t mode = S_ISDIR(st.st_mode) ? 0x41FFu : 0x81B6u;
    int16_t nlink = 1;
    int32_t sz = (int32_t)st.st_size;
    int32_t at = (int32_t)st.st_atime, mt = (int32_t)st.st_mtime, ct = (int32_t)st.st_ctime;
    memcpy(out + 6, &mode, 2);
    memcpy(out + 8, &nlink, 2);
    memcpy(out + 20, &sz, 4);
    memcpy(out + 24, &at, 4);
    memcpy(out + 28, &mt, 4);
    memcpy(out + 32, &ct, 4);
    RET(0);
}

typedef struct {
    DIR *dir;
    char dirpath[1024];
    char pat[260];
} crt_find_t;

static int crt_find_step(crt_find_t *f, uint8_t *fd, int wide)
{
    struct dirent *de;
    while ((de = readdir(f->dir)) != NULL) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        if (fnmatch(f->pat, de->d_name, FNM_CASEFOLD) != 0) continue;
        char full[1400];
        snprintf(full, sizeof full, "%s/%s", f->dirpath, de->d_name);
        struct stat st;
        memset(&st, 0, sizeof st);
        stat(full, &st);
        memset(fd, 0, wide ? 560 : 304);
        uint32_t attr = S_ISDIR(st.st_mode) ? 0x10u : 0x20u;
        int64_t tc = (int64_t)st.st_ctime, ta = (int64_t)st.st_atime, tw = (int64_t)st.st_mtime;
        int64_t sz = S_ISDIR(st.st_mode) ? 0 : (int64_t)st.st_size;
        memcpy(fd + 0, &attr, 4);
        memcpy(fd + 8, &tc, 8);
        memcpy(fd + 16, &ta, 8);
        memcpy(fd + 24, &tw, 8);
        memcpy(fd + 32, &sz, 8);
        if (wide) {
            utf8_to_w16(de->d_name, (uint16_t *)(fd + 40), 260);
        } else {
            snprintf((char *)(fd + 40), 260, "%s", de->d_name);
        }
        return 0;
    }
    return -1;
}

static uint64_t crt_find_open(const char *spec, uint8_t *fd, int wide)
{
    if (!spec || !*spec || !fd) return (uint64_t)-1;
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s", spec);
    for (char *p = tmp; *p; p++) if (*p == '\\') *p = '/';
    char *sl = strrchr(tmp, '/');
    char dirwin[1024], pat[260];
    if (sl) {
        *sl = 0;
        snprintf(dirwin, sizeof dirwin, "%s", tmp[0] ? tmp : ".");
        snprintf(pat, sizeof pat, "%s", sl[1] ? sl + 1 : "*");
    } else {
        snprintf(dirwin, sizeof dirwin, ".");
        snprintf(pat, sizeof pat, "%s", tmp);
    }
    if (!strcmp(pat, "*.*")) snprintf(pat, sizeof pat, "*");
    char dhost[1024];
    w64_host_path(dirwin, dhost, sizeof dhost);
    DIR *d = opendir(dhost);
    if (!d) return (uint64_t)-1;
    crt_find_t *f = calloc(1, sizeof *f);
    if (!f) { closedir(d); return (uint64_t)-1; }
    f->dir = d;
    snprintf(f->dirpath, sizeof f->dirpath, "%s", dhost);
    snprintf(f->pat, sizeof f->pat, "%s", pat);
    if (crt_find_step(f, fd, wide) != 0) {
        closedir(d);
        free(f);
        return (uint64_t)-1;
    }
    return (uint64_t)(uintptr_t)f;
}

static void crt_findfirst64_(CPU *c) { RET(crt_find_open(AS(0), (uint8_t *)AP(1), 0)); }
static void crt_wfindfirst64_(CPU *c) { char *u = w16_to_utf8(AW(0), -1); uint64_t h = crt_find_open(u, (uint8_t *)AP(1), 1); free(u); RET(h); }
static void crt_findnext64_(CPU *c) { crt_find_t *f = (crt_find_t *)AP(0); RET((f && f != (void *)-1 && A(1)) ? (uint64_t)(int64_t)crt_find_step(f, (uint8_t *)AP(1), 0) : (uint64_t)-1); }
static void crt_wfindnext64_(CPU *c) { crt_find_t *f = (crt_find_t *)AP(0); RET((f && f != (void *)-1 && A(1)) ? (uint64_t)(int64_t)crt_find_step(f, (uint8_t *)AP(1), 1) : (uint64_t)-1); }
static void crt_findclose_(CPU *c)
{
    crt_find_t *f = (crt_find_t *)AP(0);
    if (!f || f == (void *)-1) RET((uint64_t)-1);
    if (f->dir) closedir(f->dir);
    free(f);
    RET(0);
}
static void crt_msize_(CPU *c)
{
    void *p = AP(0);
    RET(p ? (uint64_t)malloc_usable_size(p) : 0);
}
static __thread char *t_strtok_ctx;
static void crt_strtok_(CPU *c)
{
    char *s = (char *)AP(0);
    const char *d = AS(1);
    if (!d) RET(0);
    char *r = strtok_r(s, d, &t_strtok_ctx);
    RET((uint64_t)(uintptr_t)r);
}
static void crt_strlwr_(CPU *c)
{
    char *s = (char *)AP(0);
    if (s) for (char *p = s; *p; p++) *p = (char)tolower((unsigned char)*p);
    RET(A(0));
}
static void crt_splitpath_(CPU *c)
{
    const char *path = AS(0);
    char *drive = (char *)AP(1), *dir = (char *)AP(2), *fname = (char *)AP(3), *ext = (char *)AP(4);
    if (drive) drive[0] = 0;
    if (dir) dir[0] = 0;
    if (fname) fname[0] = 0;
    if (ext) ext[0] = 0;
    if (!path) RETV();
    const char *p = path;
    if (p[0] && p[1] == ':') {
        if (drive) { drive[0] = p[0]; drive[1] = ':'; drive[2] = 0; }
        p += 2;
    }
    const char *sl = NULL;
    for (const char *q = p; *q; q++) if (*q == '\\' || *q == '/') sl = q;
    const char *base = sl ? (sl + 1) : p;
    if (dir && sl) {
        size_t n = (size_t)(sl - p + 1);
        if (n > 255) n = 255;
        memcpy(dir, p, n); dir[n] = 0;
    }
    const char *dot = strrchr(base, '.');
    if (dot) {
        if (fname) { size_t n = (size_t)(dot - base); if (n > 255) n = 255; memcpy(fname, base, n); fname[n] = 0; }
        if (ext) snprintf(ext, 256, "%s", dot);
    } else {
        if (fname) snprintf(fname, 256, "%s", base);
    }
    RETV();
}
static void kcd2_write_path(const char *win, char *out, size_t cap)
{
    char hp[1024];
    w64_host_path(win, hp, sizeof hp);
    if (w64_userdir[0] && w64_gamedir[0]) {
        size_t gl = strlen(w64_gamedir);
        if (!strncmp(hp, w64_gamedir, gl) && (hp[gl] == '/' || hp[gl] == 0)) {
            snprintf(out, cap, "%s/game_overlay%s", w64_userdir, hp + gl);
        } else {
            snprintf(out, cap, "%s", hp);
        }
    } else {
        snprintf(out, cap, "%s", hp);
    }
    char d[1024];
    snprintf(d, sizeof d, "%s", out);
    for (char *q = d + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(d, 0777); *q = '/'; }
}
static void crt_fsopen_(CPU *c)
{
    const char *name = AS(0), *mode = AS(1);
    if (!name || !mode) RET(0);
    char p[1024];
    int wr = (strchr(mode, 'w') || strchr(mode, 'a') || strchr(mode, '+'));
    if (wr) kcd2_write_path(name, p, sizeof p);
    else w64_host_path(name, p, sizeof p);
    char hm[16]; size_t j = 0;
    for (size_t i = 0; mode[i] && j + 1 < sizeof hm; i++)
        if (mode[i] != 't' && mode[i] != 'b' && mode[i] != 'S' && mode[i] != 'R' && mode[i] != 'c' && mode[i] != 'n')
            hm[j++] = mode[i];
    hm[j] = 0;
    FILE *f = fopen(p, hm[0] ? hm : "rb");
    RET((uint64_t)(uintptr_t)f);
}
static void winmm_timeGetDevCaps_(CPU *c)
{
    if (A(0) && AU(1) >= 8) { wr32(A(0), 1); wr32(A(0) + 4, 1000000); }
    RET(0);
}
static void k32_GetVersionExA_(CPU *c)
{
    uint64_t p = A(0);
    if (!p) RET(0);
    uint32_t sz = rd32(p);
    if (sz >= 148) {
        memset((uint8_t *)AP(0) + 4, 0, sz - 4);
        wr32(p + 4, 10); wr32(p + 8, 0); wr32(p + 12, 19045); wr32(p + 16, 2);
    }
    RET(1);
}
static void k32_CopyFileA_(CPU *c)
{
    const char *src = AS(0), *dst = AS(1);
    int fail_if_exists = AI(2);
    if (!src || !dst) RET(0);
    char hs[1024], hd[1024];
    w64_host_path(src, hs, sizeof hs);
    kcd2_write_path(dst, hd, sizeof hd);
    struct stat st;
    if (fail_if_exists && stat(hd, &st) == 0) { w64_set_last_error(80); RET(0); }
    FILE *in = fopen(hs, "rb");
    if (!in) { w64_set_last_error(2); RET(0); }
    FILE *out = fopen(hd, "wb");
    if (!out) { fclose(in); w64_set_last_error(5); RET(0); }
    uint8_t buf[65536]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, n, out);
    fclose(in); fclose(out);
    RET(1);
}
static void adv_GetNamedSecurityInfoA_(CPU *c)
{
    /* Return ERROR_ACCESS_DENIED (5) cleanly so caller skips NT ACL audit without dereferencing NULL out-ptrs */
    RET(5);
}
static void adv_AccessCheck_(CPU *c)
{
    if (A(5)) wr32(A(5), 0x1F01FFu); /* granted access */
    if (A(6)) wr32(A(6), 1);         /* access status = TRUE */
    RET(1);
}
static void sh_CreateDirectoryExA_(CPU *c)
{
    const char *path = AS(1);
    if (path && *path) {
        char hp[1024];
        kcd2_write_path(path, hp, sizeof hp);
        mkdir(hp, 0777);
    }
    RET(0); /* ERROR_SUCCESS */
}
static void k32_SetDllDirectoryW_(CPU *c) { RET(1); }
static void k32_SetHandleCount_(CPU *c) { RET(AU(0)); }
static void k32_GetWindowsDirectoryA_(CPU *c)
{
    char *dst = (char *)AP(0); uint32_t cap = AU(1);
    const char *s = "C:\\Windows";
    uint32_t len = (uint32_t)strlen(s);
    if (!dst || cap <= len) RET(len + 1);
    memcpy(dst, s, len + 1);
    RET(len);
}
static void k32_GetVolumePathNameA_(CPU *c)
{
    char *dst = (char *)AP(1); uint32_t cap = AU(2);
    if (!dst || cap < 4) RET(0);
    memcpy(dst, "C:\\", 4);
    RET(1);
}
static void k32_GetVolumeNameForVolumeMountPointA_(CPU *c)
{
    char *dst = (char *)AP(1); uint32_t cap = AU(2);
    const char *v = "\\\\?\\Volume{00000000-0000-0000-0000-000000000001}\\";
    if (!dst || cap <= strlen(v)) RET(0);
    strcpy(dst, v);
    RET(1);
}
static void k32_GetDiskFreeSpaceExA_(CPU *c)
{
    uint64_t avail = 100ULL << 30, total = 256ULL << 30;
    if (A(1)) wr64(A(1), avail);
    if (A(2)) wr64(A(2), total);
    if (A(3)) wr64(A(3), avail);
    RET(1);
}
static void k32_GetPrivateProfileStringA_(CPU *c)
{
    const char *def = A(2) ? AS(2) : "";
    char *out = (char *)AP(3);
    uint32_t cap = AU(4);
    if (!out || !cap) RET(0);
    size_t n = strlen(def);
    if (n >= cap) n = cap - 1;
    memcpy(out, def, n); out[n] = 0;
    RET(n);
}
static void u32_GetKeyboardType_(CPU *c)
{
    int t = AI(0);
    RET(t == 0 ? 4 : (t == 2 ? 12 : 0));
}
static void crt_strtime_(CPU *c)
{
    char *buf = (char *)AP(0);
    if (buf) { time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm); strftime(buf, 9, "%H:%M:%S", &tm); }
    RET(A(0));
}
static void crt_strdate_(CPU *c)
{
    char *buf = (char *)AP(0);
    if (buf) { time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm); strftime(buf, 9, "%m/%d/%y", &tm); }
    RET(A(0));
}
static void crt_lc_codepage_func_(CPU *c) { RET(65001); }
static void secur32_GetUserNameExA_(CPU *c)
{
    char *buf = (char *)AP(1); uint64_t psz = A(2);
    const char *u = "Henry";
    uint32_t need = (uint32_t)strlen(u) + 1;
    if (psz) {
        uint32_t cap = rd32(psz);
        if (!buf || cap < need) { wr32(psz, need); RET(0); }
        memcpy(buf, u, need);
        wr32(psz, need - 1);
        RET(1);
    }
    RET(0);
}

/* ---- DirectInput8 COM stub (Keyboard + Mouse devices so CryInput succeeds and reaches XInput) ---- */
typedef struct {
    uint64_t vtbl;
    uint32_t kind; /* 1 = keyboard, 2 = mouse */
} di8_dev_t;

static uint64_t g_di8_vtbl[16];
static uint64_t g_di8_dev_vtbl[32];
static uint64_t g_di8_obj;
static di8_dev_t g_di8_kbd;
static di8_dev_t g_di8_mouse;

static void di8_qi_(CPU *c) { if (A(2)) wr64(A(2), A(0)); RET(0); }
static void di8_addref_(CPU *c) { RET(1); }
static void di8_release_(CPU *c) { RET(0); }
static void di8_ok_(CPU *c) { RET(0); }
static void di8_enotimpl_(CPU *c) { RET(0x80004001u); }

static void di8_dev_get_caps_(CPU *c)
{
    di8_dev_t *d = (di8_dev_t *)AP(0);
    uint64_t p = A(1);
    if (!p) RET(0x80070057u);
    uint32_t sz = rd32(p);
    if (sz >= 0x2c) {
        memset((void *)(uintptr_t)(p + 4), 0, sz - 4);
        wr32(p + 4, 1); /* DIDC_ATTACHED (not polled) */
        if (d && d->kind == 1) {
            wr32(p + 8, 0x413); /* DI8DEVTYPE_KEYBOARD | PCENH */
            wr32(p + 16, 128);  /* dwButtons */
        } else {
            wr32(p + 8, 0x212); /* DI8DEVTYPE_MOUSE | WHEEL */
            wr32(p + 12, 3);    /* dwAxes */
            wr32(p + 16, 5);    /* dwButtons */
        }
    }
    RET(0);
}
typedef struct {
    uint32_t ofs;
    uint32_t data;
    uint32_t ts;
    uint32_t seq;
} di8_ev_t;

#define DI8_QSIZE 256
typedef struct {
    di8_ev_t q[DI8_QSIZE];
    uint32_t head, tail;
} di8_ring_t;

static pthread_mutex_t g_di8_mu = PTHREAD_MUTEX_INITIALIZER;
static uint8_t  g_di8_keys[256];
static uint8_t  g_di8_mbtn[8];
static int32_t  g_di8_mx, g_di8_my, g_di8_mz;
static uint32_t g_di8_seq = 1;
static di8_ring_t g_di8_kq, g_di8_mq;

static void di8_push(di8_ring_t *r, uint32_t ofs, uint32_t data)
{
    uint32_t next = (r->tail + 1) & (DI8_QSIZE - 1);
    if (next == r->head) r->head = (r->head + 1) & (DI8_QSIZE - 1);
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    r->q[r->tail].ofs  = ofs;
    r->q[r->tail].data = data;
    r->q[r->tail].ts   = (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
    r->q[r->tail].seq  = g_di8_seq++;
    r->tail = next;
}

void kcd2_di8_key(uint8_t dik, int down)
{
    if (!dik) return;
    pthread_mutex_lock(&g_di8_mu);
    uint8_t val = down ? 0x80u : 0x00u;
    g_di8_keys[dik] = val;
    di8_push(&g_di8_kq, dik, val);
    pthread_mutex_unlock(&g_di8_mu);
}

void kcd2_di8_mouse(int dx, int dy, uint16_t buttons, int16_t wheel)
{
    pthread_mutex_lock(&g_di8_mu);
    if (dx) { g_di8_mx += dx; di8_push(&g_di8_mq, 0 /* DIMOFS_X */, (uint32_t)(int32_t)dx); }
    if (dy) { g_di8_my += dy; di8_push(&g_di8_mq, 4 /* DIMOFS_Y */, (uint32_t)(int32_t)dy); }
    if (wheel) { g_di8_mz += wheel; di8_push(&g_di8_mq, 8 /* DIMOFS_Z */, (uint32_t)(int32_t)wheel); }
    if (buttons & 0x0001) { g_di8_mbtn[0] = 0x80; di8_push(&g_di8_mq, 12, 0x80); }
    if (buttons & 0x0002) { g_di8_mbtn[0] = 0x00; di8_push(&g_di8_mq, 12, 0x00); }
    if (buttons & 0x0004) { g_di8_mbtn[1] = 0x80; di8_push(&g_di8_mq, 13, 0x80); }
    if (buttons & 0x0008) { g_di8_mbtn[1] = 0x00; di8_push(&g_di8_mq, 13, 0x00); }
    if (buttons & 0x0010) { g_di8_mbtn[2] = 0x80; di8_push(&g_di8_mq, 14, 0x80); }
    if (buttons & 0x0020) { g_di8_mbtn[2] = 0x00; di8_push(&g_di8_mq, 14, 0x00); }
    pthread_mutex_unlock(&g_di8_mu);
}

static void di8_dev_get_state_(CPU *c)
{
    di8_dev_t *d = (di8_dev_t *)AP(0);
    uint32_t cb = AU(1);
    uint8_t *dst = (uint8_t *)AP(2);
    if (dst && cb) {
        memset(dst, 0, cb);
        pthread_mutex_lock(&g_di8_mu);
        if (d && d->kind == 1) {
            uint32_t n = cb < 256 ? cb : 256;
            memcpy(dst, g_di8_keys, n);
        } else if (d && d->kind == 2 && cb >= 16) {
            int32_t x = g_di8_mx, y = g_di8_my, z = g_di8_mz;
            g_di8_mx = g_di8_my = g_di8_mz = 0;
            memcpy(dst + 0, &x, 4);
            memcpy(dst + 4, &y, 4);
            memcpy(dst + 8, &z, 4);
            uint32_t nb = cb >= 20 ? 8 : 4;
            memcpy(dst + 12, g_di8_mbtn, nb);
        }
        pthread_mutex_unlock(&g_di8_mu);
    }
    RET(0);
}
static void di8_dev_get_data_(CPU *c)
{
    /* GetDeviceData(this, cbObjectData, rgdod, pdwInOut, dwFlags) */
    di8_dev_t *d = (di8_dev_t *)AP(0);
    uint32_t stride = AU(1);
    uint64_t rgdod = A(2);
    uint64_t pcnt = A(3);
    uint32_t flags = AU(4); /* DIGDD_PEEK = 1 */
    if (!pcnt) RET(0x80070057u);
    uint32_t max_out = rd32(pcnt);
    if (stride < 16) stride = 24;
    pthread_mutex_lock(&g_di8_mu);
    di8_ring_t *r = (d && d->kind == 1) ? &g_di8_kq : &g_di8_mq;
    uint32_t n = 0;
    uint32_t idx = r->head;
    while (idx != r->tail && n < max_out) {
        if (rgdod) {
            uint64_t p = rgdod + (uint64_t)n * stride;
            wr32(p + 0, r->q[idx].ofs);
            wr32(p + 4, r->q[idx].data);
            wr32(p + 8, r->q[idx].ts);
            wr32(p + 12, r->q[idx].seq);
            if (stride >= 24) wr64(p + 16, 0);
        }
        idx = (idx + 1) & (DI8_QSIZE - 1);
        n++;
    }
    if (!(flags & 1)) r->head = idx;
    pthread_mutex_unlock(&g_di8_mu);
    wr32(pcnt, n);
    RET(0);
}
static void di8_dev_get_obj_info_(CPU *c)
{
    uint64_t p = A(1);
    if (p) {
        uint32_t sz = rd32(p);
        if (sz > 4) memset((void *)(uintptr_t)(p + 4), 0, sz - 4);
    }
    RET(0);
}
static void di8_dev_get_dev_info_(CPU *c)
{
    di8_dev_t *d = (di8_dev_t *)AP(0);
    uint64_t p = A(1);
    if (p) {
        uint32_t sz = rd32(p);
        if (sz > 4) memset((void *)(uintptr_t)(p + 4), 0, sz - 4);
        if (sz >= 40) wr32(p + 36, (d && d->kind == 1) ? 0x413 : 0x212);
    }
    RET(0);
}
static void di8_create_device_(CPU *c)
{
    /* CreateDevice(this, rguid, lplpDirectInputDevice, pUnkOuter) */
    uint64_t rguid = A(1), out = A(2);
    if (!out) RET(0x80070057u);
    uint32_t d1 = rguid ? rd32(rguid) : 0;
    if (!g_di8_dev_vtbl[0]) {
        for (int i = 0; i < 32; i++) g_di8_dev_vtbl[i] = w64_hostfn("IDirectInputDevice8::ok", di8_ok_);
        g_di8_dev_vtbl[0]  = w64_hostfn("IDirectInputDevice8::QI", di8_qi_);
        g_di8_dev_vtbl[1]  = w64_hostfn("IDirectInputDevice8::AddRef", di8_addref_);
        g_di8_dev_vtbl[2]  = w64_hostfn("IDirectInputDevice8::Release", di8_release_);
        g_di8_dev_vtbl[3]  = w64_hostfn("IDirectInputDevice8::GetCapabilities", di8_dev_get_caps_);
        g_di8_dev_vtbl[9]  = w64_hostfn("IDirectInputDevice8::GetDeviceState", di8_dev_get_state_);
        g_di8_dev_vtbl[10] = w64_hostfn("IDirectInputDevice8::GetDeviceData", di8_dev_get_data_);
        g_di8_dev_vtbl[14] = w64_hostfn("IDirectInputDevice8::GetObjectInfo", di8_dev_get_obj_info_);
        g_di8_dev_vtbl[15] = w64_hostfn("IDirectInputDevice8::GetDeviceInfo", di8_dev_get_dev_info_);
        g_di8_dev_vtbl[18] = w64_hostfn("IDirectInputDevice8::CreateEffect", di8_enotimpl_);
        g_di8_kbd.vtbl = (uint64_t)(uintptr_t)g_di8_dev_vtbl; g_di8_kbd.kind = 1;
        g_di8_mouse.vtbl = (uint64_t)(uintptr_t)g_di8_dev_vtbl; g_di8_mouse.kind = 2;
    }
    if (d1 == 0x6F1D2B61u) { /* GUID_SysKeyboard */
        wr64(out, (uint64_t)(uintptr_t)&g_di8_kbd);
        RET(0);
    }
    if (d1 == 0x6F1D2B60u) { /* GUID_SysMouse */
        wr64(out, (uint64_t)(uintptr_t)&g_di8_mouse);
        RET(0);
    }
    wr64(out, 0);
    RET(0x80040154u); /* DIERR_DEVICENOTREG — controllers go through XInput */
}
static void dinput8_DirectInput8Create_(CPU *c)
{
    /* DirectInput8Create(hinst, dwVersion, riidltf, ppvOut, punkOuter) */
    uint64_t out = A(3);
    if (!g_di8_vtbl[0]) {
        for (int i = 0; i < 16; i++) g_di8_vtbl[i] = w64_hostfn("IDirectInput8::ok", di8_ok_);
        g_di8_vtbl[0] = w64_hostfn("IDirectInput8::QI", di8_qi_);
        g_di8_vtbl[1] = w64_hostfn("IDirectInput8::AddRef", di8_addref_);
        g_di8_vtbl[2] = w64_hostfn("IDirectInput8::Release", di8_release_);
        g_di8_vtbl[3] = w64_hostfn("IDirectInput8::CreateDevice", di8_create_device_);
        g_di8_obj = (uint64_t)(uintptr_t)g_di8_vtbl;
    }
    if (out) wr64(out, (uint64_t)(uintptr_t)&g_di8_obj);
    w64_log("[dinput8] DirectInput8Create -> stub IDirectInput8 (kbd+mouse; XInput for pads)");
    RET(0);
}

static void ws2_inet_ntoa_(CPU *c)
{
    static char buf[32];
    uint32_t ip = AU(0);
    snprintf(buf, sizeof buf, "%u.%u.%u.%u", ip & 255, (ip >> 8) & 255, (ip >> 16) & 255, (ip >> 24) & 255);
    RET((uint64_t)(uintptr_t)buf);
}
static void ws2_getnameinfo_(CPU *c) { RET(11001); /* WSAHOST_NOT_FOUND */ }
static void k32_CreateIoCompletionPort_(CPU *c) { w64_set_last_error(50); RET(0); }

static void kcd2_mkdirs(const char *path)
{
    char buf[1400];
    snprintf(buf, sizeof buf, "%s", path);
    for (char *p = buf + 1; *p; p++) {
        if (*p == '/') { *p = '\0'; mkdir(buf, 0777); *p = '/'; }
    }
    mkdir(buf, 0777);
}

static int kcd2_has_text_pak(const char *gamedir, const char *lang)
{
    char locdir[1400], want[96];
    snprintf(locdir, sizeof locdir, "%s/Localization", gamedir);
    snprintf(want, sizeof want, "%s_xml.pak", lang);
    DIR *dp = opendir(locdir);
    if (!dp) return 0;
    int found = 0;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (strcasecmp(de->d_name, want) == 0) { found = 1; break; }
    }
    closedir(dp);
    return found;
}

static int kcd2_extract_attr_lang(const char *xml, char *dst, size_t cap)
{
    const char *p = strstr(xml, "name=\"g_language\"");
    if (!p) return 0;
    const char *end = strchr(p, '>');
    const char *v = strstr(p, "value=\"");
    if (!v || (end && v > end)) return 0;
    v += 7;
    const char *ve = strchr(v, '"');
    if (!ve || ve == v || (end && ve > end)) return 0;
    size_t len = (size_t)(ve - v);
    if (len >= cap) len = cap - 1;
    memcpy(dst, v, len);
    dst[len] = 0;
    return 1;
}

void w64_kcd2_seed_language(const char *gamedir, const char *userdir, char *out_lang, size_t cap)
{
    const w64_locale_t *loc = w64_active_locale();
    const char *target = loc->kcd2_name;
    if (!kcd2_has_text_pak(gamedir, target)) target = "english";

    const char *sdir = getenv("W64_SAVEDIR");
    char def_saves[1400];
    if (!sdir || !*sdir) {
        snprintf(def_saves, sizeof def_saves, "%s/saves", userdir);
        sdir = def_saves;
    }

    char prof_dir[1500], attr_path[1600], tmp_path[1620], marker_path[1500];
    snprintf(prof_dir, sizeof prof_dir, "%s/kingdomcome2/profiles/default", sdir);
    snprintf(attr_path, sizeof attr_path, "%s/attributes.xml", prof_dir);
    snprintf(tmp_path, sizeof tmp_path, "%s/attributes.xml.tmp", prof_dir);
    snprintf(marker_path, sizeof marker_path, "%s/.lang_seeded", userdir);

    struct stat mst;
    int already_seeded = (stat(marker_path, &mst) == 0);

    char *buf = NULL;
    size_t flen = 0;
    FILE *rf = fopen(attr_path, "rb");
    if (rf) {
        if (fseek(rf, 0, SEEK_END) == 0) {
            long sz = ftell(rf);
            if (sz > 0 && sz < (256 * 1024)) {
                rewind(rf);
                buf = (char *)malloc((size_t)sz + 1);
                if (buf) {
                    flen = fread(buf, 1, (size_t)sz, rf);
                    buf[flen] = 0;
                }
            }
        }
        fclose(rf);
    }

    char existing[64] = {0};
    int has_attr = (buf && kcd2_extract_attr_lang(buf, existing, sizeof existing));
    int has_any_attr = (buf && strstr(buf, "<Attr ") != NULL);

    if (already_seeded && (has_attr || has_any_attr)) {
        snprintf(out_lang, cap, "%s", has_attr ? existing : "english");
        w64_log("[locale] system=%s (%s) -> keeping profile text=%s", loc->bcp47, loc->eng_name, out_lang);
        free(buf);
        return;
    }

    kcd2_mkdirs(prof_dir);
    FILE *wf = fopen(tmp_path, "wb");
    if (wf) {
        if (!buf || !strstr(buf, "<Attributes")) {
            fprintf(wf,
                "<?xml version=\"1.0\" encoding=\"us-ascii\"?>\n"
                "<Attributes Version=\"31\">\n"
                " <Attr name=\"g_language\" value=\"%s\"/>\n"
                "</Attributes>\n", target);
        } else if (has_attr) {
            const char *np = strstr(buf, "name=\"g_language\"");
            const char *vp = np ? strstr(np, "value=\"") : NULL;
            const char *ve = vp ? strchr(vp + 7, '"') : NULL;
            if (vp && ve) {
                fwrite(buf, 1, (size_t)((vp + 7) - buf), wf);
                fputs(target, wf);
                fwrite(ve, 1, flen - (size_t)(ve - buf), wf);
            } else {
                fwrite(buf, 1, flen, wf);
            }
        } else {
            const char *close_tag = strstr(buf, "</Attributes>");
            if (close_tag) {
                fwrite(buf, 1, (size_t)(close_tag - buf), wf);
                fprintf(wf, " <Attr name=\"g_language\" value=\"%s\"/>\n", target);
                fwrite(close_tag, 1, flen - (size_t)(close_tag - buf), wf);
            } else {
                const char *open_tag = strstr(buf, "<Attributes");
                const char *self_end = open_tag ? strstr(open_tag, "/>") : NULL;
                if (self_end) {
                    const char *trim = self_end;
                    while (trim > open_tag && trim[-1] == ' ') trim--;
                    fwrite(buf, 1, (size_t)(trim - buf), wf);
                    fprintf(wf, ">\n <Attr name=\"g_language\" value=\"%s\"/>\n</Attributes>", target);
                    fwrite(self_end + 2, 1, flen - (size_t)((self_end + 2) - buf), wf);
                } else {
                    fprintf(wf,
                        "<?xml version=\"1.0\" encoding=\"us-ascii\"?>\n"
                        "<Attributes Version=\"31\">\n"
                        " <Attr name=\"g_language\" value=\"%s\"/>\n"
                        "</Attributes>\n", target);
                }
            }
        }
        fclose(wf);
        rename(tmp_path, attr_path);
    }

    FILE *mf = fopen(marker_path, "wb");
    if (mf) { fprintf(mf, "%s\n", target); fclose(mf); }
    free(buf);

    snprintf(out_lang, cap, "%s", target);
    w64_log("[locale] system=%s (%s) -> seeded kcd2 text=%s", loc->bcp47, loc->eng_name, out_lang);
}

static char *kcd2_xml_upsert_attr(char *buf, const char *key, const char *val)
{
    if (!buf) return NULL;
    char pat[128];
    snprintf(pat, sizeof pat, "name=\"%s\"", key);
    char *np = strstr(buf, pat);
    if (np) {
        char *vp = strstr(np, "value=\"");
        char *ve = vp ? strchr(vp + 7, '"') : NULL;
        if (vp && ve) {
            size_t pre = (size_t)((vp + 7) - buf);
            size_t vlen = strlen(val);
            size_t post = strlen(ve);
            char *nb = (char *)malloc(pre + vlen + post + 1);
            if (!nb) return buf;
            memcpy(nb, buf, pre);
            memcpy(nb + pre, val, vlen);
            memcpy(nb + pre + vlen, ve, post + 1);
            free(buf);
            return nb;
        }
    }
    char *close_tag = strstr(buf, "</Attributes>");
    if (!close_tag) return buf;
    char line[256];
    snprintf(line, sizeof line, "\t<Attr name=\"%s\" value=\"%s\" />\n", key, val);
    size_t pre = (size_t)(close_tag - buf);
    size_t llen = strlen(line);
    size_t post = strlen(close_tag);
    char *nb = (char *)malloc(pre + llen + post + 1);
    if (!nb) return buf;
    memcpy(nb, buf, pre);
    memcpy(nb + pre, line, llen);
    memcpy(nb + pre + llen, close_tag, post + 1);
    free(buf);
    return nb;
}

/* Synchronize launcher resolution, AMD FSR 2.0 upscaling, and MotionBlur into CryEngine's
 * profile attributes.xml so profile login does not overwrite user.cfg/autoexec.cfg settings. */
void w64_kcd2_sync_graphics_attrs(const char *userdir, int sw, int sh, int upscaler, int preset)
{
    const char *sdir = getenv("W64_SAVEDIR");
    char def_saves[1400];
    if (!sdir || !*sdir) {
        snprintf(def_saves, sizeof def_saves, "%s/saves", userdir);
        sdir = def_saves;
    }
    char prof_dir[1500], attr_path[1600], tmp_path[1620];
    snprintf(prof_dir, sizeof prof_dir, "%s/kingdomcome2/profiles/default", sdir);
    snprintf(attr_path, sizeof attr_path, "%s/attributes.xml", prof_dir);
    snprintf(tmp_path, sizeof tmp_path, "%s/attributes.xml.tmp", prof_dir);

    FILE *rf = fopen(attr_path, "rb");
    if (!rf) return;
    if (fseek(rf, 0, SEEK_END) != 0) { fclose(rf); return; }
    long sz = ftell(rf);
    if (sz <= 0 || sz >= (256 * 1024)) { fclose(rf); return; }
    rewind(rf);
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(rf); return; }
    size_t n = fread(buf, 1, (size_t)sz, rf);
    buf[n] = 0;
    fclose(rf);
    if (!strstr(buf, "</Attributes>")) { free(buf); return; }

    char num[32];
    snprintf(num, sizeof num, "%d", sw);
    buf = kcd2_xml_upsert_attr(buf, "res_x", num);
    snprintf(num, sizeof num, "%d", sh);
    buf = kcd2_xml_upsert_attr(buf, "res_y", num);
    if (upscaler > 0) {
        int qm = (upscaler == 1) ? 0 : (upscaler == 2 ? 1 : (upscaler == 3 ? 2 : 3));
        buf = kcd2_xml_upsert_attr(buf, "upscalingTechnology", "1");
        snprintf(num, sizeof num, "%d", qm);
        buf = kcd2_xml_upsert_attr(buf, "upscalingMode", num);
        buf = kcd2_xml_upsert_attr(buf, "upscalingSharpness", "0.3");
    } else {
        buf = kcd2_xml_upsert_attr(buf, "upscalingTechnology", "0");
    }
    if (preset <= 1) {
        buf = kcd2_xml_upsert_attr(buf, "r_MotionBlur", "0");
    }

    FILE *wf = fopen(tmp_path, "wb");
    if (wf) {
        fwrite(buf, 1, strlen(buf), wf);
        fclose(wf);
        rename(tmp_path, attr_path);
    }
    free(buf);
}

static void u32_GetKeyboardLayoutNameA_(CPU *c)
{
    char *dst = (char *)AP(0);
    if (!dst) RET(0);
    strcpy(dst, w64_active_locale()->klid);
    RET(1);
}
static void k32_GetComputerNameExA_(CPU *c)
{
    char *buf = (char *)AP(1);
    uint64_t psize = A(2);
    const char *name = "KCD2-ANDROID";
    uint32_t len = (uint32_t)strlen(name);
    if (!psize) RET(0);
    uint32_t cap = rd32(psize);
    if (!buf || cap <= len) {
        wr32(psize, len + 1);
        w64_set_last_error(234 /* ERROR_MORE_DATA */);
        RET(0);
    }
    memcpy(buf, name, len + 1);
    wr32(psize, len);
    RET(1);
}
extern void *w64_local_alloc(size_t n);
static void adv_ConvertSidToStringSidA_(CPU *c)
{
    uint64_t out_ptr = A(1);
    if (!out_ptr) RET(0);
    char *s = (char *)w64_local_alloc(32);
    if (!s) RET(0);
    strcpy(s, "S-1-5-1000");
    wr64(out_ptr, (uint64_t)(uintptr_t)s);
    RET(1);
}
static void crt_memicmp_(CPU *c)
{
    const unsigned char *a = (const unsigned char *)AP(0);
    const unsigned char *b = (const unsigned char *)AP(1);
    size_t n = (size_t)A(2);
    if (!a || !b) RET(0);
    for (size_t i = 0; i < n; i++) {
        int ca = tolower(a[i]), cb = tolower(b[i]);
        if (ca != cb) RET((uint32_t)(ca - cb));
    }
    RET(0);
}
static void adv_LookupAccountNameA_(CPU *c)
{
    /* (lpSystemName, lpAccountName, Sid, cbSid, ReferencedDomainName, cchReferencedDomainName, peUse) */
    uint8_t *sid = AP(2);
    uint64_t p_cbsid = A(3);
    char *dom = (char *)(uintptr_t)w64_arg(c, 4);
    uint64_t p_cchdom = w64_arg(c, 5);
    uint64_t p_use = w64_arg(c, 6);
    const char *dname = "KCD2";
    uint32_t dlen = (uint32_t)strlen(dname);
    uint32_t need_sid = 12; /* S-1-5-1000 */
    uint32_t cur_sid = p_cbsid ? rd32(p_cbsid) : 0;
    uint32_t cur_dom = p_cchdom ? rd32(p_cchdom) : 0;
    if (!sid || cur_sid < need_sid || !dom || cur_dom <= dlen) {
        if (p_cbsid) wr32(p_cbsid, need_sid);
        if (p_cchdom) wr32(p_cchdom, dlen + 1);
        w64_set_last_error(122 /* ERROR_INSUFFICIENT_BUFFER */);
        RET(0);
    }
    memset(sid, 0, need_sid);
    sid[0] = 1; sid[1] = 1; sid[7] = 5;
    uint32_t rid = 1000;
    memcpy(sid + 8, &rid, 4);
    memcpy(dom, dname, dlen + 1);
    if (p_cbsid) wr32(p_cbsid, need_sid);
    if (p_cchdom) wr32(p_cchdom, dlen);
    if (p_use) wr32(p_use, 1 /* SidTypeUser */);
    RET(1);
}

/* ---- IMalloc (CoGetMalloc for dxcompiler.dll) + UCRT locale helpers ---- */
static uint64_t g_imalloc_vt[9];
static uint64_t g_imalloc_obj[2];
static int g_imalloc_ready = 0;

static void imalloc_qi_(CPU *c)
{
    uint64_t out = A(2);
    if (out) wr64(out, (uint64_t)(uintptr_t)g_imalloc_obj);
    RET(0);
}
static void imalloc_addref_(CPU *c) { RET(2); }
static void imalloc_release_(CPU *c) { RET(1); }
static void imalloc_alloc_(CPU *c)
{
    size_t n = (size_t)A(1);
    void *p = malloc(n ? n : 16);
    RET((uint64_t)(uintptr_t)p);
}
static void imalloc_realloc_(CPU *c)
{
    void *p = AP(1);
    size_t n = (size_t)A(2);
    if (!n) { free(p); RET(0); }
    RET((uint64_t)(uintptr_t)realloc(p, n));
}
static void imalloc_free_(CPU *c) { free(AP(1)); RETV(); }
static void imalloc_getsize_(CPU *c) { RET((uint64_t)-1); }
static void imalloc_didalloc_(CPU *c) { RET((uint32_t)-1); }
static void imalloc_minimize_(CPU *c) { RETV(); }

static void ole32_CoGetMalloc_(CPU *c)
{
    uint64_t out = A(1);
    if (!out) RET(0x80004003u /* E_POINTER */);
    if (!g_imalloc_ready) {
        g_imalloc_vt[0] = w64_hostfn("IMalloc::QI", imalloc_qi_);
        g_imalloc_vt[1] = w64_hostfn("IMalloc::AddRef", imalloc_addref_);
        g_imalloc_vt[2] = w64_hostfn("IMalloc::Release", imalloc_release_);
        g_imalloc_vt[3] = w64_hostfn("IMalloc::Alloc", imalloc_alloc_);
        g_imalloc_vt[4] = w64_hostfn("IMalloc::Realloc", imalloc_realloc_);
        g_imalloc_vt[5] = w64_hostfn("IMalloc::Free", imalloc_free_);
        g_imalloc_vt[6] = w64_hostfn("IMalloc::GetSize", imalloc_getsize_);
        g_imalloc_vt[7] = w64_hostfn("IMalloc::DidAlloc", imalloc_didalloc_);
        g_imalloc_vt[8] = w64_hostfn("IMalloc::HeapMinimize", imalloc_minimize_);
        g_imalloc_obj[0] = (uint64_t)(uintptr_t)g_imalloc_vt;
        g_imalloc_ready = 1;
    }
    wr64(out, (uint64_t)(uintptr_t)g_imalloc_obj);
    RET(0);
}

static uint16_t g_ucrt_pctype[257];
static int g_ucrt_pctype_ready = 0;
static void crt_pctype_func_(CPU *c)
{
    if (!g_ucrt_pctype_ready) {
        g_ucrt_pctype[0] = 0; /* EOF (-1) */
        for (int ch = 0; ch < 256; ch++) {
            uint16_t m = 0;
            if (isupper(ch)) m |= 0x0101u;
            if (islower(ch)) m |= 0x0102u;
            if (isdigit(ch)) m |= 0x0004u;
            if (isspace(ch)) m |= 0x0008u;
            if (ispunct(ch)) m |= 0x0010u;
            if (iscntrl(ch)) m |= 0x0020u;
            if (ch == ' ' || ch == '\t') m |= 0x0040u;
            if (isxdigit(ch)) m |= 0x0080u;
            g_ucrt_pctype[ch + 1] = m;
        }
        g_ucrt_pctype_ready = 1;
    }
    RET((uint64_t)(uintptr_t)&g_ucrt_pctype[1]);
}
static pthread_mutex_t g_locale_mu;
static pthread_once_t g_locale_once = PTHREAD_ONCE_INIT;
static void init_locale_mu(void)
{
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&g_locale_mu, &a);
    pthread_mutexattr_destroy(&a);
}
static void crt_lock_locales_(CPU *c) { pthread_once(&g_locale_once, init_locale_mu); pthread_mutex_lock(&g_locale_mu); RETV(); }
static void crt_unlock_locales_(CPU *c) { pthread_once(&g_locale_once, init_locale_mu); pthread_mutex_unlock(&g_locale_mu); RETV(); }
static uint64_t g_lc_names[6] = { 0, 0, 0, 0, 0, 0 };
static void crt_lc_locale_name_func_(CPU *c) { RET((uint64_t)(uintptr_t)g_lc_names); }
static void crt_mb_cur_max_func_(CPU *c) { RET(1); }
static struct {
    const char *decimal_point;
    const char *thousands_sep;
    const char *grouping;
    const char *int_curr_symbol;
    const char *currency_symbol;
    const char *mon_decimal_point;
    const char *mon_thousands_sep;
    const char *mon_grouping;
    const char *positive_sign;
    const char *negative_sign;
    char int_frac_digits, frac_digits, p_cs_precedes, p_sep_by_space;
    char n_cs_precedes, n_sep_by_space, p_sign_posn, n_sign_posn;
    const uint16_t *w_decimal_point;
    const uint16_t *w_thousands_sep;
    const uint16_t *w_int_curr_symbol;
    const uint16_t *w_currency_symbol;
    const uint16_t *w_mon_decimal_point;
    const uint16_t *w_mon_thousands_sep;
    const uint16_t *w_positive_sign;
    const uint16_t *w_negative_sign;
} g_win_lconv;
static const uint16_t g_wdot[2] = { '.', 0 };
static const uint16_t g_wempty[1] = { 0 };
static int g_win_lconv_ready = 0;
static void crt_localeconv_(CPU *c)
{
    if (!g_win_lconv_ready) {
        g_win_lconv.decimal_point = ".";
        g_win_lconv.thousands_sep = "";
        g_win_lconv.grouping = "";
        g_win_lconv.int_curr_symbol = "";
        g_win_lconv.currency_symbol = "";
        g_win_lconv.mon_decimal_point = "";
        g_win_lconv.mon_thousands_sep = "";
        g_win_lconv.mon_grouping = "";
        g_win_lconv.positive_sign = "";
        g_win_lconv.negative_sign = "";
        g_win_lconv.int_frac_digits = 127; g_win_lconv.frac_digits = 127;
        g_win_lconv.p_cs_precedes = 127; g_win_lconv.p_sep_by_space = 127;
        g_win_lconv.n_cs_precedes = 127; g_win_lconv.n_sep_by_space = 127;
        g_win_lconv.p_sign_posn = 127; g_win_lconv.n_sign_posn = 127;
        g_win_lconv.w_decimal_point = g_wdot;
        g_win_lconv.w_thousands_sep = g_wempty;
        g_win_lconv.w_int_curr_symbol = g_wempty;
        g_win_lconv.w_currency_symbol = g_wempty;
        g_win_lconv.w_mon_decimal_point = g_wempty;
        g_win_lconv.w_mon_thousands_sep = g_wempty;
        g_win_lconv.w_positive_sign = g_wempty;
        g_win_lconv.w_negative_sign = g_wempty;
        g_win_lconv_ready = 1;
    }
    RET((uint64_t)(uintptr_t)&g_win_lconv);
}
static void crt_mbsrtowcs_(CPU *c)
{
    uint16_t *dst = (uint16_t *)AP(0);
    uint64_t psrc = A(1);
    size_t len = (size_t)A(2);
    const unsigned char *s = psrc ? (const unsigned char *)(uintptr_t)rd64(psrc) : NULL;
    if (!s) RET(0);
    size_t n = 0;
    while (*s && (!dst || n < len)) {
        if (dst) dst[n] = (uint16_t)*s;
        s++; n++;
    }
    if (dst && n < len) dst[n] = 0;
    if (dst && psrc) wr64(psrc, *s ? (uint64_t)(uintptr_t)s : 0);
    RET(n);
}

static void ntdll_RtlGetDeviceFamilyInfoEnum_(CPU *c)
{
    /* RtlGetDeviceFamilyInfoEnum(pullUAPInfo, pulDeviceFamily, pulDeviceForm)
     * Report DEVICEFORM_GAMING_HANDHELD (0x2e) so CryEngine enables native XInput on Android handhelds. */
    if (A(0)) wr64(A(0), 0);
    if (A(1)) wr32(A(1), 3 /* DEVICEFAMILYINFOENUM_DESKTOP */);
    if (A(2)) wr32(A(2), 0x2e /* DEVICEFAMILYDEVICEFORM_GAMING_HANDHELD */);
    RETV();
}

static const w64_export_t kcd2_exports[] = {
    /* UCRT convert/math/string/time/runtime/fs/mb */
    { "api-ms-win-crt-convert-l1-1-0.dll", "_strtol_l", crt_strtol_l_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "strtol", crt_strtol_l_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "strtoul", crt_strtoul_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_strtoul_l", crt_strtoul_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "atol", crt_atol_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_itoa", crt_itoa_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_ltoa", crt_itoa_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_ultoa", crt_ultoa_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_ui64toa", crt_ui64toa_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "strtof", crt_strtof_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_strtof_l", crt_strtof_l_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "strtod", crt_strtod_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_strtod_l", crt_strtod_l_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "strtoll", crt_strtoi64_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "strtoull", crt_strtoull_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_strtoui64", crt_strtoull_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_strtoui64_l", crt_strtoull_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_strtoi64", crt_strtoi64_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_strtoi64_l", crt_strtoi64_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "mbstowcs", crt_mbstowcs_ },
    { "api-ms-win-crt-environment-l1-1-0.dll", "__p__wenviron", crt_p_wenviron_ },
    { "api-ms-win-crt-environment-l1-1-0.dll", "_wgetenv", crt_wgetenv_ },
    { "api-ms-win-crt-filesystem-l1-1-0.dll", "_fullpath", crt_fullpath_ },
    { "api-ms-win-crt-filesystem-l1-1-0.dll", "_wfullpath", crt_wfullpath_ },
    { "api-ms-win-crt-filesystem-l1-1-0.dll", "_wstat64", ret_neg1_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "_create_locale", ret1_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "_free_locale", retv_ },
    { "api-ms-win-crt-math-l1-1-0.dll", "rint", crt_rint_ },
    { "api-ms-win-crt-math-l1-1-0.dll", "copysign", crt_copysign_ },
    { "api-ms-win-crt-math-l1-1-0.dll", "copysignf", crt_copysignf_ },
    { "api-ms-win-crt-math-l1-1-0.dll", "fminf", crt_fminf_ },
    { "api-ms-win-crt-math-l1-1-0.dll", "fmaxf", crt_fmaxf_ },
    { "api-ms-win-crt-math-l1-1-0.dll", "cbrtf", crt_cbrtf_ },
    { "api-ms-win-crt-math-l1-1-0.dll", "sinh", crt_sinh_ },
    { "api-ms-win-crt-math-l1-1-0.dll", "asinh", crt_asinh_ },
    { "api-ms-win-crt-math-l1-1-0.dll", "_fdsign", crt_fdsign_ },
    { "api-ms-win-crt-math-l1-1-0.dll", "_fdopen", ret0_ },
    { "api-ms-win-crt-multibyte-l1-1-0.dll", "_mbsnbcmp", crt_mbsnbcmp_ },
    { "api-ms-win-crt-multibyte-l1-1-0.dll", "_mbspbrk", crt_mbspbrk_ },
    { "api-ms-win-crt-runtime-l1-1-0.dll", "__sys_nerr", crt_sys_nerr_ },
    { "api-ms-win-crt-runtime-l1-1-0.dll", "__sys_errlist", crt_sys_errlist_ },
    { "api-ms-win-crt-runtime-l1-1-0.dll", "_beginthread", crt_beginthread_ },
    { "api-ms-win-crt-runtime-l1-1-0.dll", "_beginthreadex", crt_beginthreadex_ },
    { "api-ms-win-crt-runtime-l1-1-0.dll", "_endthreadex", crt_endthreadex_ },
    { "api-ms-win-crt-runtime-l1-1-0.dll", "_Exit", crt_Exit_ },
    { "api-ms-win-crt-string-l1-1-0.dll", "wcscpy", crt_wcscpy_ },
    { "api-ms-win-crt-string-l1-1-0.dll", "_wcsdup", crt_wcsdup_ },
    { "api-ms-win-crt-string-l1-1-0.dll", "wcscmp", crt_wcscmp_ },
    { "api-ms-win-crt-string-l1-1-0.dll", "wcslen", crt_wcslen_ },
    { "api-ms-win-crt-string-l1-1-0.dll", "wcsnlen", crt_wcsnlen_ },
    { "api-ms-win-crt-string-l1-1-0.dll", "strcpy", crt_strcpy_ },
    { "api-ms-win-crt-string-l1-1-0.dll", "strtok", crt_strtok_ },
    { "api-ms-win-crt-string-l1-1-0.dll", "isupper", crt_isupper_ },
    { "api-ms-win-crt-time-l1-1-0.dll", "_mkgmtime64", crt_mkgmtime64_ },
    { "api-ms-win-crt-time-l1-1-0.dll", "_ftime64", crt_ftime64_ },
    { "api-ms-win-crt-utility-l1-1-0.dll", "rand_s", crt_rand_s_ },
    { "api-ms-win-crt-stdio-l1-1-0.dll", "_open_osfhandle", ret_neg1_ },
    { "api-ms-win-crt-stdio-l1-1-0.dll", "_get_stream_buffer_pointers", ret0_ },
    { "api-ms-win-crt-stdio-l1-1-0.dll", "fgetpos", ret_neg1_ },
    { "api-ms-win-crt-stdio-l1-1-0.dll", "fsetpos", ret_neg1_ },
    { "api-ms-win-crt-stdio-l1-1-0.dll", "_creat", ret_neg1_ },
    { "api-ms-win-crt-stdio-l1-1-0.dll", "_wfsopen", ret0_ },
    { "MSVCP140.dll", "?uncaught_exceptions@std@@YAHXZ", crt_uncaught_exc_ },
    { "MSVCP140.dll", "_Query_perf_frequency", msvcp_Query_perf_frequency_ },
    { "MSVCP140.dll", "_Query_perf_counter", msvcp_Query_perf_counter_ },
    { "MSVCP140.dll", "_Xtime_get_ticks", msvcp_Xtime_get_ticks_ },

    /* KERNEL32 / GDI32 / USER32 / ADVAPI32 / SETUPAPI / SHELL32 / ole32 / IMM32 / WS2_32 */
    { "KERNEL32.dll", "GetHandleInformation", k32_GetHandleInformation_ },
    { "KERNEL32.dll", "CreateNamedPipeW", ret_neg1_ },
    { "KERNEL32.dll", "SetProcessAffinityMask", ret1_ },
    { "KERNEL32.dll", "ReOpenFile", ret_neg1_ },
    { "KERNEL32.dll", "SetConsoleOutputCP", ret1_ },
    { "KERNEL32.dll", "Process32FirstW", ret0_ },
    { "KERNEL32.dll", "Process32NextW", ret0_ },
    { "KERNEL32.dll", "GetGeoInfoA", ret0_ },
    { "KERNEL32.dll", "SetThreadStackGuarantee", k32_SetThreadStackGuarantee_ },
    { "KERNEL32.dll", "SetThreadPriorityBoost", ret1_ },
    { "KERNEL32.dll", "VirtualQueryEx", k32_VirtualQueryEx_ },
    { "GDI32.dll", "CreateBitmap", gdi_CreateBitmap_ },
    { "GDI32.dll", "CreatePen", gdi_CreatePen_ },
    { "GDI32.dll", "CreateFontW", gdi_CreateFontW_ },
    { "GDI32.dll", "CreateDIBSection", gdi_CreateDIBSection_ },
    { "GDI32.dll", "MoveToEx", ret1_ },
    { "GDI32.dll", "Polygon", ret1_ },
    { "GDI32.dll", "ExtTextOutW", ret1_ },
    { "GDI32.dll", "SetTextAlign", ret0_ },
    { "GDI32.dll", "RoundRect", ret1_ },
    { "GDI32.dll", "Rectangle", ret1_ },
    { "USER32.dll", "CreateIconIndirect", u32_CreateIconIndirect_ },
    { "USER32.dll", "IsWindowUnicode", ret1_ },
    { "USER32.dll", "DefWindowProcA", ret0_ },
    { "USER32.dll", "RegisterDeviceNotificationA", u32_RegisterDeviceNotificationA_ },
    { "USER32.dll", "LoadAcceleratorsW", ret0_ },
    { "USER32.dll", "DestroyAcceleratorTable", ret1_ },
    { "USER32.dll", "TranslateAcceleratorW", ret0_ },
    { "USER32.dll", "DrawIconEx", ret1_ },
    { "USER32.dll", "LoadCursorFromFileW", ret0_ },
    { "USER32.dll", "SetWindowRgn", ret1_ },
    { "USER32.dll", "GetDCEx", ret1_ },
    { "USER32.dll", "InsertMenuItemW", ret1_ },
    { "USER32.dll", "TrackPopupMenu", ret0_ },
    { "IMM32.dll", "ImmGetProperty", ret0_ },
    { "IMM32.dll", "ImmGetIMEFileNameW", ret0_ },
    { "IMM32.dll", "ImmGetDescriptionW", ret0_ },
    { "SHELL32.dll", "ShellExecuteExW", ret0_ },
    { "ole32.dll", "ReleaseStgMedium", retv_ },
    { "SETUPAPI.dll", "SetupDiGetClassDevsExW", ret_neg1_ },
    { "SETUPAPI.dll", "SetupDiGetClassDevsW", ret_neg1_ },
    { "SETUPAPI.dll", "SetupDiOpenDevRegKey", ret_neg1_ },
    { "SETUPAPI.dll", "SetupDiGetDevicePropertyW", ret0_ },
    { "SETUPAPI.dll", "SetupDiEnumDeviceInterfaces", ret0_ },
    { "SETUPAPI.dll", "CM_Get_Device_IDW", ret1_ },
    { "WS2_32.dll", "WSAStringToAddressW", ret_neg1_ },
    { "WS2_32.dll", "WSAAddressToStringW", ret_neg1_ },
    { "WS2_32.dll", "InetNtopW", ret0_ },
    { "WS2_32.dll", "getnameinfo", ws2_getnameinfo_ },
    { "WS2_32.dll", "WSARecvFrom", ret_neg1_ },
    { "WS2_32.dll", "WSASendTo", ret_neg1_ },
    { "WS2_32.dll", "#12", ws2_inet_ntoa_ },
    { "WS2_32.dll", "inet_ntoa", ws2_inet_ntoa_ },
    { "WS2_32.dll", "#52", ret0_ },
    { "WS2_32.dll", "gethostbyname", ret0_ },
    { "WS2_32.dll", "#53", ret0_ },
    { "DINPUT8.dll", "DirectInput8Create", dinput8_DirectInput8Create_ },
    { "dinput8.dll", "DirectInput8Create", dinput8_DirectInput8Create_ },
    { "KERNEL32.dll", "CreateIoCompletionPort", k32_CreateIoCompletionPort_ },
    { "ADVAPI32.dll", "CryptDestroyKey", ret1_ },
    { "ADVAPI32.dll", "CryptSetHashParam", ret0_ },
    { "ADVAPI32.dll", "CryptGetProvParam", ret0_ },
    { "ADVAPI32.dll", "CryptGetUserKey", ret0_ },
    { "ADVAPI32.dll", "CryptExportKey", ret0_ },
    { "ADVAPI32.dll", "CryptDecrypt", ret0_ },
    { "ADVAPI32.dll", "CryptSignHashW", ret0_ },
    { "ADVAPI32.dll", "RegisterEventSourceW", ret0_ },
    { "ADVAPI32.dll", "DeregisterEventSource", ret1_ },
    { "ADVAPI32.dll", "ReportEventW", ret1_ },
    { "ADVAPI32.dll", "AllocateLocallyUniqueId", adv_AllocateLocallyUniqueId_ },
    { "psapi.dll", "EnumProcesses", psapi_EnumProcesses_ },
    { "psapi.dll", "EnumProcessModules", psapi_EnumProcessModules_ },
    { "psapi.dll", "GetModuleFileNameExW", psapi_GetModuleFileNameExW_ },
    { "psapi.dll", "GetModuleBaseNameW", psapi_GetModuleBaseNameW_ },
    { "psapi.dll", "GetModuleInformation", psapi_GetModuleInformation_ },
    { "psapi.dll", "GetModuleBaseNameA", psapi_GetModuleBaseNameA_ },
    { "psapi.dll", "GetPerformanceInfo", psapi_GetPerformanceInfo_ },
    { "SHLWAPI.dll", "PathStripToRootA", shlwapi_PathStripToRootA_ },
    { "SHLWAPI.dll", "PathIsRelativeA", shlwapi_PathIsRelativeA_ },
    { "SHLWAPI.dll", "StrDupW", shlwapi_StrDupW_ },
    { "SHLWAPI.dll", "StrStrIA", shlwapi_StrStrIA_ },
    { "SHLWAPI.dll", "PathFileExistsA", shlwapi_PathFileExistsA_ },
    { "api-ms-win-crt-filesystem-l1-1-0.dll", "_wstat32", crt_wstat32_ },
    { "api-ms-win-crt-filesystem-l1-1-0.dll", "_findfirst64", crt_findfirst64_ },
    { "api-ms-win-crt-filesystem-l1-1-0.dll", "_findnext64", crt_findnext64_ },
    { "api-ms-win-crt-filesystem-l1-1-0.dll", "_wfindfirst64", crt_wfindfirst64_ },
    { "api-ms-win-crt-filesystem-l1-1-0.dll", "_wfindnext64", crt_wfindnext64_ },
    { "api-ms-win-crt-filesystem-l1-1-0.dll", "_findclose", crt_findclose_ },
    { "KERNEL32.dll", "SetDllDirectoryW", k32_SetDllDirectoryW_ },
    { "KERNEL32.dll", "SetHandleCount", k32_SetHandleCount_ },
    { "KERNEL32.dll", "GetWindowsDirectoryA", k32_GetWindowsDirectoryA_ },
    { "KERNEL32.dll", "GetVolumePathNameA", k32_GetVolumePathNameA_ },
    { "KERNEL32.dll", "GetVolumeNameForVolumeMountPointA", k32_GetVolumeNameForVolumeMountPointA_ },
    { "KERNEL32.dll", "GetDiskFreeSpaceExA", k32_GetDiskFreeSpaceExA_ },
    { "KERNEL32.dll", "GetPrivateProfileStringA", k32_GetPrivateProfileStringA_ },
    { "KERNEL32.dll", "VerifyVersionInfoA", ret1_ },
    { "USER32.dll", "GetKeyboardType", u32_GetKeyboardType_ },
    { "api-ms-win-crt-time-l1-1-0.dll", "_strtime", crt_strtime_ },
    { "api-ms-win-crt-time-l1-1-0.dll", "_strdate", crt_strdate_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "___lc_codepage_func", crt_lc_codepage_func_ },
    { "api-ms-win-crt-runtime-l1-1-0.dll", "set_terminate", ret0_ },
    { "Secur32.dll", "GetUserNameExA", secur32_GetUserNameExA_ },
    { "COMCTL32.dll", "InitCommonControlsEx", ret1_ },
    { "COMCTL32.dll", "ImageList_Destroy", ret1_ },
    { "COMCTL32.dll", "ImageList_LoadImageA", ret0_ },
    { "COMCTL32.dll", "_TrackMouseEvent", ret1_ },
    { "USER32.dll", "CreateDialogParamA", ret0_ },
    { "USER32.dll", "GetKeyboardLayoutNameA", u32_GetKeyboardLayoutNameA_ },
    { "USER32.dll", "SetWindowTextA", ret1_ },
    { "KERNEL32.dll", "GetComputerNameExA", k32_GetComputerNameExA_ },
    { "ADVAPI32.dll", "LookupAccountNameA", adv_LookupAccountNameA_ },
    { "ADVAPI32.dll", "ConvertSidToStringSidA", adv_ConvertSidToStringSidA_ },
    { "api-ms-win-crt-string-l1-1-0.dll", "_memicmp", crt_memicmp_ },
    { "ole32.dll", "CoGetMalloc", ole32_CoGetMalloc_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "__pctype_func", crt_pctype_func_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "_lock_locales", crt_lock_locales_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "_unlock_locales", crt_unlock_locales_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "___lc_locale_name_func", crt_lc_locale_name_func_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "___mb_cur_max_func", crt_mb_cur_max_func_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "localeconv", crt_localeconv_ },
    { "api-ms-win-crt-filesystem-l1-1-0.dll", "_unlock_file", retv_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "mbsrtowcs", crt_mbsrtowcs_ },
    { "USER32.dll", "GetDlgItem", ret0_ },
    { "USER32.dll", "LoadAcceleratorsA", ret0_ },
    { "SHELL32.dll", "SHCreateDirectoryExA", sh_CreateDirectoryExA_ },
    { "SHELL32.dll", "ShellExecuteA", ret0_ },
    { "SHELL32.dll", "ShellExecuteExA", ret0_ },
    { "api-ms-win-crt-heap-l1-1-0.dll", "_msize", crt_msize_ },
    { "api-ms-win-crt-string-l1-1-0.dll", "_strlwr", crt_strlwr_ },
    { "api-ms-win-crt-filesystem-l1-1-0.dll", "_splitpath", crt_splitpath_ },
    { "api-ms-win-crt-stdio-l1-1-0.dll", "_fsopen", crt_fsopen_ },
    { "WINMM.dll", "timeGetDevCaps", winmm_timeGetDevCaps_ },
    { "KERNEL32.dll", "GetVersionExA", k32_GetVersionExA_ },
    { "KERNEL32.dll", "CopyFileA", k32_CopyFileA_ },
    { "ADVAPI32.dll", "GetNamedSecurityInfoA", adv_GetNamedSecurityInfoA_ },
    { "ADVAPI32.dll", "ImpersonateSelf", ret1_ },
    { "ADVAPI32.dll", "OpenThreadToken", ret0_ },
    { "ADVAPI32.dll", "AccessCheck", adv_AccessCheck_ },
    { "ADVAPI32.dll", "RevertToSelf", ret1_ },
    { "ADVAPI32.dll", "MapGenericMask", retv_ },
    { "ADVAPI32.dll", "EventRegister", ret0_ },
    { "ADVAPI32.dll", "EventWriteTransfer", ret0_ },
    { "ADVAPI32.dll", "EventUnregister", ret0_ },
    { "api-ms-win-crt-stdio-l1-1-0.dll", "_wopen", ret_neg1_ },
    { "api-ms-win-crt-stdio-l1-1-0.dll", "_locking", ret0_ },
    { "ntdll.dll", "RtlGetDeviceFamilyInfoEnum", ntdll_RtlGetDeviceFamilyInfoEnum_ },
    { 0 }
};

__attribute__((constructor(105))) static void kcd2_compat_init(void) { w64_register(kcd2_exports); }
