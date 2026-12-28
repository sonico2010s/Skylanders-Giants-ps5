/*
 * Giants PS5 probe: does a PS5 title give the ReXGlue runtime what it needs?
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Reproduces rexglue-sdk's guest memory layout (src/system/xmemory.cpp,
 * map_info), its write-watch faults, its guest threads and a fiber switch.
 * Results go to klog and to /app0/giants-probe.log.
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include "platform.h"

/* ---- log ------------------------------------------------------------- */
static int log_fd = -1;
static int failures;

static void say(const char *fmt, ...) {
    char line[512] = "giants-probe: ";
    size_t n = strlen(line);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line + n, sizeof line - n - 1, fmt, ap);
    va_end(ap);
    strcat(line, "\n");
    probe_klog(line);
    if (log_fd >= 0) {
        if (write(log_fd, line, strlen(line)) > 0)
            fsync(log_fd);
    }
}

static int check(int ok, const char *what) {
    say("%s  %s", ok ? "PASS" : "FAIL", what);
    failures += !ok;
    return ok;
}

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static void memory_report(const char *when) {
    struct ps5_memory_stats s;
    if (ps5_memory_query(&s))
        say("memory %s: direct total %llu MiB, free %llu MiB, largest %llu MiB, flexible %llu MiB",
            when, (unsigned long long)(s.total_bytes >> 20), (unsigned long long)(s.free_bytes >> 20),
            (unsigned long long)(s.largest_bytes >> 20), (unsigned long long)(s.flexible_bytes >> 20));
    else
        say("memory %s: unknown", when);
}

/* ---- guest memory ---------------------------------------------------- */
#define ARENA_BYTES 0x120000000ull /* backing object: 4.5 GiB */
#define SPAN_BYTES 0x120000000ull  /* guest views */

static const struct view { uint64_t start, end, target; const char *name; } views[] = {
    {0x00000000, 0x3FFFFFFF, 0x000000000, "virtual 4k"},
    {0x40000000, 0x7EFFFFFF, 0x040000000, "virtual 64k"},
    {0x7F000000, 0x7FFFFFFF, 0x100000000, "gpu writeback"},
    {0x80000000, 0x8FFFFFFF, 0x080000000, "xex 64k"},
    {0x90000000, 0x9FFFFFFF, 0x080000000, "xex 4k"},
    {0xA0000000, 0xBFFFFFFF, 0x100000000, "physical 64k"},
    {0xC0000000, 0xDFFFFFFF, 0x100000000, "physical 16m"},
    /* 0x100001000 rounded down to the host page, as rexglue does; it adds the
     * 0x1000 back on the CPU side. */
    {0xE0000000, 0xFFFFFFFF, 0x100000000, "physical 4k"},
    {0x100000000, 0x11FFFFFFF, 0x100000000, "physical raw"},
};
#define VIEW_COUNT (sizeof views / sizeof views[0])

static uint8_t *base;

static volatile uint32_t *g32(uint64_t guest) { return (volatile uint32_t *)(base + guest); }

static int test_guest_memory(struct ps5_shm *shm) {
    memory_report("before the arena");
    say("allocating the %llu MiB arena", (unsigned long long)(ARENA_BYTES >> 20));
    double t0 = now();
    int rc = ps5_shm_create(ARENA_BYTES, shm);
    say("ps5_shm_create -> 0x%x in %.2f s", (unsigned)rc, now() - t0);
    if (!check(rc == 0, "4.5 GiB of direct memory in one object"))
        return 0;
    memory_report("with the arena");

    void *span = NULL;
    for (uint64_t at = 0x1000000000ull; at < 0x8000000000ull; at += 0x1000000000ull) {
        if (ps5_vrange_reserve_at((void *)at, SPAN_BYTES) == 0) {
            span = (void *)at;
            break;
        }
    }
    say("guest base %p", span);
    if (!check(span != NULL, "a contiguous 4.5 GiB virtual range"))
        return 0;
    base = span;

    int all = 1;
    for (size_t i = 0; i < VIEW_COUNT; i++) {
        void *got = NULL;
        size_t len = (size_t)(views[i].end - views[i].start + 1);
        rc = ps5_shm_map(shm, (size_t)views[i].target, len, base + views[i].start,
                         PS5_SHM_READ | PS5_SHM_WRITE, PS5_SHM_FIXED, &got);
        if (rc != 0) {
            say("view %zu (%s) -> 0x%x", i, views[i].name, (unsigned)rc);
            all = 0;
        }
    }
    if (!check(all, "nine fixed views of one object"))
        return 0;

    *g32(0x80001000) = 0x11111111;
    check(*g32(0x90001000) == 0x11111111, "0x80000000 and 0x90000000 alias");
    *g32(0x100200000) = 0x22222222;
    check(*g32(0xA0200000) == 0x22222222 && *g32(0xC0200000) == 0x22222222 &&
              *g32(0xE0200000) == 0x22222222,
          "A, C and E views alias physical memory");
    *g32(0xA0300000) = 0x33333333;
    check(*g32(0x100300000) == 0x33333333, "a write through 0xA0000000 reaches physical memory");
    *g32(0x00200000) = 0x44444444;
    check(*g32(0x100200000) == 0x22222222, "virtual memory does not alias physical memory");

    struct ps5_shm radv;
    rc = ps5_shm_create(2048ull << 20, &radv);
    check(rc == 0, "2 GiB still free for the Vulkan driver beside the arena");
    if (rc == 0)
        ps5_shm_destroy(&radv);
    return 1;
}

/* ---- faults ---------------------------------------------------------- */
#define PAGE 0x4000u

static volatile sig_atomic_t fault_count, fault_signal, fault_was_write;
static uint8_t *volatile fault_address;
static uint8_t *volatile watched;

static void on_fault(int sig, siginfo_t *info, void *context) {
    uint8_t *at = info->si_addr;
    if (!watched || at < watched || at >= watched + PAGE) {
        say("unexpected signal %d at %p rip 0x%llx", sig, (void *)at,
            (unsigned long long)probe_rip(context));
        _exit(3);
    }
    fault_count++;
    fault_signal = sig;
    fault_address = at;
    fault_was_write = probe_is_write(context);
    if (probe_protect(watched, PAGE, PROT_READ | PROT_WRITE) != 0)
        _exit(4);
}

static void *fault_thread(void *arg) {
    *(volatile uint32_t *)arg = 0x66666666;
    return NULL;
}

static void test_faults(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_fault;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    check(sigaction(SIGSEGV, &sa, NULL) == 0 && sigaction(SIGBUS, &sa, NULL) == 0,
          "fault handlers installed");

    uint8_t *page = base + 0xA0400000;
    say("protecting a page of the physical view");
    int rc = probe_protect(page, PAGE, PROT_READ);
    if (!check(rc == 0, "a view's page can be made read-only"))
        return;
    watched = page;
    *g32(0x100400000) = 1;
    check(fault_count == 0, "the other views of that page stay writable");
    *g32(0xA0400010) = 0x55555555;
    say("fault: signal %d at %p, write %d", (int)fault_signal, (void *)fault_address,
        (int)fault_was_write);
    check(fault_count == 1 && fault_address == page + 0x10 && fault_was_write &&
              *g32(0x100400010) == 0x55555555,
          "write fault reported, handled and resumed");

    probe_protect(page, PAGE, PROT_NONE);
    uint32_t read_back = *g32(0xA0400010);
    check(fault_count == 2 && !fault_was_write && read_back == 0x55555555,
          "read fault on a no-access page");

    rc = probe_protect(page + 0x1000, 0x1000, PROT_READ);
    int before = fault_count;
    *g32(0xA0400020) = 2;
    say("4 KiB protect at +0x1000 -> %d; a write at +0x20 %s", rc,
        fault_count > before ? "faulted (16 KiB granularity)" : "did not fault");
    probe_protect(page, PAGE, PROT_READ | PROT_WRITE);

    probe_protect(page, PAGE, PROT_READ);
    pthread_t thread;
    before = fault_count;
    if (pthread_create(&thread, NULL, fault_thread, page + 0x40) == 0) {
        pthread_join(thread, NULL);
        check(fault_count == before + 1, "fault handled on a second thread");
    } else {
        check(0, "thread for the fault test");
    }

    before = fault_count;
    double t0 = now();
    for (int i = 0; i < 4000; i++) {
        probe_protect(page, PAGE, PROT_READ);
        *g32(0xA0400000) = i;
    }
    double each = (now() - t0) / 4000 * 1e6;
    check(fault_count - before == 4000, "4000 protect and fault rounds");
    say("one protect + fault + unprotect: %.1f us", each);
    watched = NULL;
    signal(SIGSEGV, SIG_DFL);
    signal(SIGBUS, SIG_DFL);
}

/* ---- threads --------------------------------------------------------- */
static _Thread_local int thread_mark;

static int burn(int depth) {
    volatile char frame[16384];
    memset((char *)frame, depth, sizeof frame);
    return depth ? burn(depth - 1) + frame[100] - depth : 0;
}

static void *guest_thread(void *arg) {
    thread_mark = (int)(intptr_t)arg;
    int deep = burn(32); /* about 512 KiB of stack */
    usleep(1000);
    return (void *)(intptr_t)(deep == 0 && thread_mark == (int)(intptr_t)arg);
}

static void test_threads(void) {
    enum { COUNT = 64 };
    pthread_t t[COUNT];
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 1u << 20);
    int made = 0, good = 0;
    say("starting %d threads with 1 MiB stacks", COUNT);
    for (; made < COUNT; made++)
        if (pthread_create(&t[made], &attr, guest_thread, (void *)(intptr_t)made) != 0)
            break;
    for (int i = 0; i < made; i++) {
        void *r = NULL;
        pthread_join(t[i], &r);
        good += r != NULL;
    }
    pthread_attr_destroy(&attr);
    say("threads made %d, good %d, page size %ld", made, good, sysconf(_SC_PAGESIZE));
    check(good == COUNT, "64 guest threads with their own stacks and TLS");
}

/* ---- fibers ---------------------------------------------------------- */
/* The port's own switch (System V x86-64), rather than ucontext's. */
void probe_switch(void **save_sp, void *load_sp);
__asm__(".text\n"
        ".p2align 4\n"
        "probe_switch:\n"
        "  pushq %rbp\n  pushq %rbx\n  pushq %r12\n  pushq %r13\n  pushq %r14\n  pushq %r15\n"
        "  subq $8, %rsp\n  stmxcsr (%rsp)\n  fnstcw 4(%rsp)\n"
        "  movq %rsp, (%rdi)\n  movq %rsi, %rsp\n"
        "  ldmxcsr (%rsp)\n  fldcw 4(%rsp)\n  addq $8, %rsp\n"
        "  popq %r15\n  popq %r14\n  popq %r13\n  popq %r12\n  popq %rbx\n  popq %rbp\n"
        "  retq\n");

static void *main_sp, *fiber_sp;
static int fiber_steps;

static void fiber_main(void) {
    volatile double x = 1.5;
    for (;;) {
        char text[64];
        snprintf(text, sizeof text, "%.2f", x); /* needs an aligned stack */
        fiber_steps += strcmp(text, "1.50") == 0;
        probe_switch(&fiber_sp, main_sp);
    }
}

static void test_fibers(void) {
    say("switching fibers");
    size_t size = 256u << 10;
    uint8_t *stack = aligned_alloc(16, size);
    if (!check(stack != NULL, "fiber stack"))
        return;
    uint64_t *top = (uint64_t *)(stack + size);
    *--top = 0;                              /* keeps rsp = 8 mod 16 at entry */
    *--top = (uint64_t)(uintptr_t)fiber_main; /* probe_switch returns here */
    for (int i = 0; i < 6; i++)
        *--top = 0;
    uint32_t control[2] = {0, 0};
    __asm__ volatile("stmxcsr %0\n\tfnstcw %1" : "=m"(control[0]), "=m"(control[1]));
    *--top = (uint64_t)control[0] | ((uint64_t)control[1] << 32);
    fiber_sp = top;
    double t0 = now();
    for (int i = 0; i < 100000; i++)
        probe_switch(&main_sp, fiber_sp);
    say("MXCSR 0x%x, one switch %.0f ns", control[0], (now() - t0) / 200000 * 1e9);
    check(fiber_steps == 100000, "100000 round trips between two fibers");
    free(stack);
}

static jmp_buf jump;
static __attribute__((noinline)) void leap(void) { longjmp(jump, 7); }

static void test_setjmp(void) {
    say("testing setjmp/longjmp");
    int r = setjmp(jump);
    if (r == 0)
        leap();
    check(r == 7, "setjmp/longjmp (the game's Lua error path)");
}

int main(void) {
    log_fd = open(PROBE_LOG, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    say("start, log file %s", log_fd >= 0 ? "open" : "NOT writable");
    struct ps5_shm shm;
    test_setjmp();
    test_threads();
    test_fibers();
    if (test_guest_memory(&shm))
        test_faults();
    say("done: %d failure(s)", failures);
    if (log_fd >= 0)
        close(log_fd);
    probe_notify(failures);
    return failures != 0;
}
