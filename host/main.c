/*
 * host/main.c - Linux x86-64 verification host for Kingdom Come: Deliverance II (vkd3d-proton D3D12 + Cranelift JIT).
 */
#define _GNU_SOURCE
#include "w64.h"
#include <dlfcn.h>
#include <execinfo.h>
#include <pthread.h>
#include <signal.h>
#include <sys/stat.h>
#include <ucontext.h>
#include <unistd.h>

extern __thread uint8_t *w64_teb;
CPU *w64_cpu(void);

void w64_shutdown(int code)
{
    w64_log("[host] exit %d", code);
    fflush(stderr);
    _exit(code);
}

static pthread_t g_game_tid;

static void on_fault(int sig, siginfo_t *si, void *uc)
{
    void *hrip = NULL;
#if defined(__x86_64__)
    if (uc) hrip = (void *)((ucontext_t *)uc)->uc_mcontext.gregs[REG_RIP];
#endif
    Dl_info dli;
    const char *hsym = (hrip && dladdr(hrip, &dli) && dli.dli_sname) ? dli.dli_sname : "?";
    uint64_t gva = 0; size_t goff = 0;
#ifdef W64_LAZY_JIT
    extern uint64_t w64_jit_lookup_host_pc(size_t host_pc, size_t *off_out);
    if (hrip) gva = w64_jit_lookup_host_pc((size_t)(uintptr_t)hrip, &goff);
#endif
    const char *w64_current_hostfn(void);
    w64_log("[host] tid=%ld sig=%d addr=%p host_rip=%p (%s) guest_fn=%#llx+%#zx (last host fn: %s) teb=%p",
            (long)gettid(), sig, si->si_addr, hrip, hsym, (unsigned long long)gva, goff, w64_current_hostfn(), (void *)w64_teb);
#if defined(__x86_64__)
    if (uc && sig != SIGUSR1) {
        uintptr_t hrsp = (uintptr_t)((ucontext_t *)uc)->uc_mcontext.gregs[REG_RSP];
        uintptr_t hrbp = (uintptr_t)((ucontext_t *)uc)->uc_mcontext.gregs[REG_RBP];
        void *topret = hrsp ? *(void **)hrsp : NULL;
        Dl_info d2; const char *s2 = (topret && dladdr(topret, &d2) && d2.dli_sname) ? d2.dli_sname : "?";
        const char *f2 = (topret && dladdr(topret, &d2) && d2.dli_fname) ? d2.dli_fname : "?";
        w64_log("  [host-stack] rsp=%#lx rbp=%#lx [rsp]=%p (%s in %s)", (unsigned long)hrsp, (unsigned long)hrbp, topret, s2, f2);
        void *bt[24];
        int nbt = backtrace(bt, 24);
        if (nbt > 0) backtrace_symbols_fd(bt, nbt, STDERR_FILENO);
    }
#endif
#ifdef W64_LAZY_JIT
    void w64_jit_sync_fault(CPU *c);
    if (w64_teb && sig != SIGUSR1) w64_jit_sync_fault(w64_cpu());
#endif
    if (w64_teb) {
        if (sig == SIGUSR1) {
            CPU *c = w64_cpu();
            w64_log("  [dump] tid=%ld rip=%#llx rsp=%#llx [rsp+0]=%#llx",
                    (long)gettid(), (unsigned long long)c->rip, (unsigned long long)c->rsp,
                    c->rsp ? (unsigned long long)rd64(c->rsp) : 0ull);
            if (pthread_equal(pthread_self(), g_game_tid)
                || c->rip == 0x180e45c68 || c->rip == 0x18098a796
                || c->rip == 0x180c2008a || c->rip == 0x1809a62db)
                w64_backtrace(c);
        } else {
            w64_backtrace(w64_cpu());
        }
    }
    fflush(stderr);
    if (sig == SIGUSR1) return;
    _exit(128 + sig);
}

static void *timeout_thread(void *arg)
{
    int secs = (int)(intptr_t)arg;
    sleep((unsigned)secs);
    w64_log("[host] timeout after %d s", secs);
    if (g_game_tid) {
        extern void w64_signal_all_threads(int sig);
        pthread_kill(g_game_tid, SIGUSR1);
        w64_signal_all_threads(SIGUSR1);
        usleep(400000);
    }
    w64_shutdown(0);
    return NULL;
}

static void *game_thread(void *arg)
{
    (void)arg;
    if (w64_load(w64_gamedir)) w64_shutdown(2);
    int r = w64_run_entry();
    w64_shutdown(r);
    return NULL;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s <KingdomComeDeliverance2 dir> [user dir]\n", argv[0]);
        return 2;
    }
    setvbuf(stderr, NULL, _IOLBF, 0);
    realpath(argv[1], w64_gamedir);
    if (argc > 2) { mkdir(argv[2], 0777); realpath(argv[2], w64_userdir); }
    else { snprintf(w64_userdir, sizeof w64_userdir, "/tmp/kcd2-user"); mkdir(w64_userdir, 0777); }
    if (getenv("W64_TRACE")) w64_trace = atoi(getenv("W64_TRACE"));
    if (chdir(w64_gamedir)) {}
    w64_log("[host] Kingdom Come: Deliverance II game=%s user=%s", w64_gamedir, w64_userdir);
    if (getenv("W64_LANG") || getenv("W64_LOCALE")) {
        char lang[64] = "english";
        w64_kcd2_seed_language(w64_gamedir, w64_userdir, lang, sizeof lang);
    }

    static uint8_t altstack[1 << 16];
    stack_t ss = { .ss_sp = altstack, .ss_size = sizeof altstack };
    sigaltstack(&ss, NULL);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_fault;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
    sigaction(SIGILL, &sa, NULL);
    sigaction(SIGFPE, &sa, NULL);
    sigaction(SIGABRT, &sa, NULL);
    sigaction(SIGUSR1, &sa, NULL);

    pthread_t th;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 64u << 20);
    pthread_create(&g_game_tid, &at, game_thread, NULL);
    if (getenv("W64_TIMEOUT")) pthread_create(&th, NULL, timeout_thread, (void *)(intptr_t)atoi(getenv("W64_TIMEOUT")));
    pthread_join(g_game_tid, NULL);
    return 0;
}
