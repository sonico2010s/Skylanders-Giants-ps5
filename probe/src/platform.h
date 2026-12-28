/* What differs between the console and the host check. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#ifdef __PROSPERO__
#include <ucontext.h>
#include <ps5platform/context.h>
#include <ps5platform/klog.h>
#include <ps5platform/memory.h>
#include <ps5platform/shm.h>

#define PROBE_LOG "/app0/giants-probe.log"

int sceKernelMprotect(const void *, size_t, int);
int sceKernelSendNotificationRequest(int, void *, size_t, int);

static inline void probe_klog(const char *s) { sceKernelDebugOutText(0, s); }
static inline uint64_t probe_rip(void *c) { return ((ucontext_t *)c)->uc_mcontext.mc_rip; }
static inline int probe_is_write(void *c) { return (((ucontext_t *)c)->uc_mcontext.mc_err & 2) != 0; }
/* mprotect first, as rexglue calls it; the kernel's own call if refused. */
static inline int probe_protect(void *p, size_t n, int prot) {
    if (mprotect(p, n, prot) == 0)
        return 0;
    return sceKernelMprotect(p, n, prot); /* CPU read 1, write 2 */
}
static inline void probe_notify(int failures) {
    struct { char unused[45]; char message[3075]; } n;
    memset(&n, 0, sizeof n);
    snprintf(n.message, sizeof n.message, "Giants probe finished: %d failure(s)", failures);
    sceKernelSendNotificationRequest(0, &n, sizeof n, 0);
}
#else
#include "../host/host_platform.h"
#endif
