/* Linux stand-in, only to check the probe's own logic. SPDX-License-Identifier: GPL-3.0-or-later */
#include <ucontext.h>
#define PROBE_LOG "giants-probe.log"
struct ps5_shm { int fd; size_t bytes; };
struct ps5_memory_stats { uint64_t total_bytes, free_bytes, largest_bytes, flexible_bytes; };
#define PS5_SHM_READ 1
#define PS5_SHM_WRITE 2
#define PS5_SHM_FIXED 1u
static inline int ps5_memory_query(struct ps5_memory_stats *s) { (void)s; return 0; }
static inline int ps5_shm_create(size_t n, struct ps5_shm *s) {
    s->fd = memfd_create("probe", 0); s->bytes = n;
    return s->fd < 0 || ftruncate(s->fd, n);
}
static inline void ps5_shm_destroy(struct ps5_shm *s) { close(s->fd); }
static inline int ps5_vrange_reserve_at(void *a, size_t n) {
    return mmap(a, n, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE | MAP_NORESERVE, -1, 0) != a;
}
static inline int ps5_shm_map(const struct ps5_shm *s, size_t off, size_t n, void *a, int prot, unsigned f, void **v) {
    (void)f; *v = mmap(a, n, prot, MAP_SHARED | MAP_FIXED, s->fd, off);
    return *v != a;
}
static inline void probe_klog(const char *s) { fputs(s, stdout); fflush(stdout); }
static inline uint64_t probe_rip(void *c) { return ((ucontext_t *)c)->uc_mcontext.gregs[REG_RIP]; }
static inline int probe_is_write(void *c) { return (((ucontext_t *)c)->uc_mcontext.gregs[REG_ERR] & 2) != 0; }
static inline int probe_protect(void *p, size_t n, int prot) { return mprotect(p, n, prot); }
static inline void probe_notify(int failures) { (void)failures; }
