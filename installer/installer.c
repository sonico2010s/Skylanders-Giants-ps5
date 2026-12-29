// Skylanders: Giants - installatore da ISO per PS5 (payload, porta 9021).
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Cerca la ISO del disco Xbox 360 in /data e sulle chiavette, controlla che il
// default.xex sia quello con cui e' stato compilato il programma, ed estrae i
// file in /data/homebrew/SGPS00002/game. Il programma compilato (cartella
// SGPS00002 con eboot.bin) viene copiato se sta accanto alla ISO. Qui dentro
// non c'e' nessun file del gioco.

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include "sha256.h"

#ifndef ROOT
#define ROOT ""  // le prove sul PC mettono qui una cartella finta
#endif
#define TARGET ROOT "/data/homebrew/SGPS00002"
#define LOG ROOT "/data/giants-installer.log"
#define SECTOR 2048

// SHA-256 del default.xex con cui e' stato compilato il programma.
#ifndef XEX_SHA256
#define XEX_SHA256 "12d1e29e4f07fbc559bc1a4988dd6bf346c3d16e30cbf862e2683e862f9fc09e"
#endif

#ifdef __PROSPERO__
typedef struct { char pad[45]; char message[3075]; } notify_t;
int sceKernelSendNotificationRequest(int, notify_t*, size_t, int);
#endif

static void say(const char* fmt, ...) {
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
#ifdef __PROSPERO__
    notify_t n;
    memset(&n, 0, sizeof n);
    snprintf(n.message, sizeof n.message, "Giants: %s", line);
    sceKernelSendNotificationRequest(0, &n, sizeof n, 0);
#endif
    printf("%s\n", line);
    FILE* f = fopen(LOG, "a");
    if (f) { fprintf(f, "%s\n", line); fclose(f); }
}

/* ---- XDVDFS, il filesystem dei dischi Xbox ----------------------------- */
typedef struct { char path[512]; uint64_t offset; uint32_t size; } entry_t;
typedef struct { entry_t* v; size_t n, cap; uint64_t bytes; } list_t;

static uint32_t le16(const uint8_t* p) { return p[0] | p[1] << 8; }
static uint32_t le32(const uint8_t* p) { return le16(p) | le16(p + 2) << 16; }

static bool read_at(FILE* f, uint64_t at, void* out, size_t n) {
    return fseeko(f, (off_t)at, SEEK_SET) == 0 && fread(out, 1, n, f) == n;
}

// Dove comincia la partizione del gioco: ISO estratta, XGD2, XGD3, XGD1.
static bool find_volume(FILE* f, uint64_t* base, uint32_t* root, uint32_t* size) {
    static const uint64_t bases[] = {0, 0x0FD90000, 0x02080000, 0x18300000};
    uint8_t d[32];
    for (int i = 0; i < 4; i++) {
        if (read_at(f, bases[i] + 32 * SECTOR, d, sizeof d) &&
            memcmp(d, "MICROSOFT*XBOX*MEDIA", 20) == 0) {
            *base = bases[i];
            *root = le32(d + 20);
            *size = le32(d + 24);
            return true;
        }
    }
    return false;
}

static bool safe_name(const char* s) {
    return *s && strcmp(s, ".") && strcmp(s, "..") && !strchr(s, '/') && !strchr(s, '\\');
}

// Una cartella e' un albero binario: ogni voce punta a sinistra e a destra.
static bool walk(FILE* f, uint64_t base, uint32_t sector, uint32_t size, const char* prefix,
                 list_t* out, int depth) {
    if (size == 0) return true;
    if (size > 16u << 20 || depth > 16) return false;
    uint8_t* dir = malloc(size);
    uint32_t* stack = malloc(sizeof *stack * (size / 14 + 2));
    uint8_t* seen = calloc(size / 4 + 1, 1);
    bool ok = dir && stack && seen && read_at(f, base + (uint64_t)sector * SECTOR, dir, size);
    size_t top = 0;
    if (ok) stack[top++] = 0;
    while (ok && top) {
        uint32_t at = stack[--top];
        if (at + 14 > size || seen[at / 4]) continue;
        seen[at / 4] = 1;
        const uint8_t* e = dir + at;
        uint32_t left = le16(e), right = le16(e + 2);
        if (left == 0xFFFF) continue;  // riempimento
        uint32_t start = le32(e + 4), length = le32(e + 8);
        uint8_t attr = e[12], len = e[13];
        if (at + 14 + len > size) { ok = false; break; }
        char name[256], path[512];
        memcpy(name, e + 14, len);
        name[len] = 0;
        if (!safe_name(name) ||
            snprintf(path, sizeof path, "%s%s", prefix, name) >= (int)sizeof path - 1) {
            ok = false;
            break;
        }
        if (attr & 0x10) {
            // L'aggiornamento della console non serve.
            if (strcasecmp(name, "$SystemUpdate")) {
                strcat(path, "/");
                ok = walk(f, base, start, length, path, out, depth + 1);
            }
        } else {
            if (out->n == out->cap) {
                out->cap = out->cap ? out->cap * 2 : 256;
                entry_t* v = realloc(out->v, out->cap * sizeof *v);
                if (!v) { ok = false; break; }
                out->v = v;
            }
            entry_t* x = &out->v[out->n++];
            strcpy(x->path, path);
            x->offset = base + (uint64_t)start * SECTOR;
            x->size = length;
            out->bytes += length;
        }
        if (left && top < size / 14) stack[top++] = left * 4;
        if (right && right != 0xFFFF && top < size / 14) stack[top++] = right * 4;
    }
    free(dir); free(stack); free(seen);
    return ok;
}

/* ---- file -------------------------------------------------------------- */
static uint8_t buffer[1 << 20];

static void make_parents(const char* path) {
    char p[1200];
    snprintf(p, sizeof p, "%s", path);
    for (char* s = p + 1; *s; s++)
        if (*s == '/') { *s = 0; mkdir(p, 0777); *s = '/'; }
}

// Scrive in un file a parte e lo rinomina quando e' intero.
static bool copy_range(FILE* in, uint64_t offset, uint64_t size, const char* target) {
    char tmp[1200];
    snprintf(tmp, sizeof tmp, "%s.part", target);
    make_parents(target);
    if (fseeko(in, (off_t)offset, SEEK_SET)) return false;
    FILE* out = fopen(tmp, "wb");
    if (!out) return false;
    bool ok = true;
    while (ok && size) {
        size_t n = size < sizeof buffer ? (size_t)size : sizeof buffer;
        ok = fread(buffer, 1, n, in) == n && fwrite(buffer, 1, n, out) == n;
        size -= n;
    }
    ok = fclose(out) == 0 && ok;
    if (ok) { chmod(tmp, 0777); ok = rename(tmp, target) == 0; }
    if (!ok) remove(tmp);
    return ok;
}

static bool xex_matches(FILE* f, const entry_t* e) {
    sha256_t s;
    sha256_init(&s);
    uint64_t left = e->size;
    if (fseeko(f, (off_t)e->offset, SEEK_SET)) return false;
    while (left) {
        size_t n = left < sizeof buffer ? (size_t)left : sizeof buffer;
        if (fread(buffer, 1, n, f) != n) return false;
        sha256_update(&s, buffer, n);
        left -= n;
    }
    char hex[65];
    sha256_hex(&s, hex);
    return strcmp(hex, XEX_SHA256) == 0;
}

// Il programma compilato, se l'utente l'ha messo accanto alla ISO.
static bool copy_tree(const char* from, const char* to, int depth) {
    DIR* d = opendir(from);
    if (!d || depth > 4) { if (d) closedir(d); return false; }
    bool ok = true;
    struct dirent* e;
    while (ok && (e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char a[1100], b[1100];
        snprintf(a, sizeof a, "%s/%s", from, e->d_name);
        snprintf(b, sizeof b, "%s/%s", to, e->d_name);
        struct stat st;
        if (stat(a, &st)) { ok = false; break; }
        if (S_ISDIR(st.st_mode)) {
            // game/ viene dalla ISO; UserData sono i salvataggi.
            if (depth == 0 && (!strcmp(e->d_name, "game") || !strcmp(e->d_name, "UserData"))) continue;
            mkdir(b, 0777);
            ok = copy_tree(a, b, depth + 1);
        } else {
            FILE* in = fopen(a, "rb");
            ok = in && copy_range(in, 0, (uint64_t)st.st_size, b);
            if (in) fclose(in);
        }
    }
    closedir(d);
    return ok;
}

static bool exists(const char* p) { struct stat st; return stat(p, &st) == 0; }

/* ---- installazione ----------------------------------------------------- */
// 1 installato, 0 non e' il disco giusto, -1 errore.
static int try_iso(const char* iso, const char* folder, int* wrong_version) {
    FILE* f = fopen(iso, "rb");
    if (!f) return 0;
    uint64_t base;
    uint32_t root, size;
    list_t files = {0};
    int result = 0;
    if (!find_volume(f, &base, &root, &size)) goto done;
    if (!walk(f, base, root, size, "", &files, 0)) { say("ISO rovinata: %s", iso); goto done; }
    const entry_t* xex = NULL;
    for (size_t i = 0; i < files.n; i++)
        if (!strcasecmp(files.v[i].path, "default.xex")) xex = &files.v[i];
    if (!xex) goto done;
    if (!xex_matches(f, xex)) { ++*wrong_version; say("%s non e' la versione giusta del gioco", iso); goto done; }

    result = -1;
    say("trovata %s", iso);
    mkdir(ROOT "/data/homebrew", 0777);
    mkdir(TARGET, 0777);

    // Spazio: conta solo quello che manca.
    uint64_t need = 0;
    char path[1100];
    struct stat st;
    for (size_t i = 0; i < files.n; i++) {
        snprintf(path, sizeof path, TARGET "/game/%s", files.v[i].path);
        if (stat(path, &st) || (uint64_t)st.st_size != files.v[i].size) need += files.v[i].size;
    }
    struct statvfs v;
    if (statvfs(TARGET, &v) == 0 && (uint64_t)v.f_bavail * v.f_frsize < need + (200u << 20)) {
        say("spazio insufficiente: servono %llu MB", (unsigned long long)((need >> 20) + 200));
        goto done;
    }

    say("estraggo %zu file (%llu MB), non spegnere la console", files.n,
        (unsigned long long)(files.bytes >> 20));
    uint64_t done_bytes = 0;
    int shown = 0;
    for (size_t i = 0; i < files.n; i++) {
        const entry_t* e = &files.v[i];
        snprintf(path, sizeof path, TARGET "/game/%s", e->path);
        // Un file gia' intero non si rifa': si puo' riprendere dopo un'interruzione.
        if ((stat(path, &st) || (uint64_t)st.st_size != e->size) &&
            !copy_range(f, e->offset, e->size, path)) {
            say("errore su %s: %s", e->path, strerror(errno));
            goto done;
        }
        done_bytes += e->size;
        int percent = files.bytes ? (int)(done_bytes * 100 / files.bytes) : 100;
        if (percent / 20 > shown / 20 && percent < 100) { shown = percent; say("%d%%", percent); }
    }

    char program[1100], eboot[1200];
    snprintf(program, sizeof program, "%s/SGPS00002", folder);
    snprintf(eboot, sizeof eboot, "%s/eboot.bin", program);
    if (exists(eboot) && strcmp(program, TARGET)) {
        say("copio il programma del gioco");
        if (!copy_tree(program, TARGET, 0)) { say("errore copiando il programma"); goto done; }
    }
    if (exists(TARGET "/eboot.bin"))
        say("installazione completata in /data/homebrew/SGPS00002");
    else
        say("file del gioco estratti. Manca eboot.bin: metti la cartella SGPS00002 accanto alla ISO e rimanda l'installatore");
    result = 1;
done:
    free(files.v);
    fclose(f);
    return result;
}

static int scan(const char* folder, int depth, int* seen, int* wrong) {
    DIR* d = opendir(folder);
    if (!d) return 0;
    int result = 0;
    struct dirent* e;
    while (!result && (e = readdir(d))) {
        if (e->d_name[0] == '.' || !strcmp(e->d_name, "homebrew")) continue;
        char p[1100];
        snprintf(p, sizeof p, "%s/%s", folder, e->d_name);
        struct stat st;
        if (stat(p, &st)) continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth < 1) result = scan(p, depth + 1, seen, wrong);
        } else {
            size_t n = strlen(e->d_name);
            if (n > 4 && !strcasecmp(e->d_name + n - 4, ".iso")) {
                ++*seen;
                result = try_iso(p, folder, wrong);
            }
        }
    }
    closedir(d);
    return result;
}

int main(void) {
    umask(0);  // il gioco deve poter scrivere nella sua cartella
    remove(LOG);
    say("cerco la ISO del gioco");
    int seen = 0, wrong = 0;
    // Prima le chiavette (usb0..usb7), poi il disco esterno e /data.
    char folder[64];
    int result = 0;
    for (int i = 0; !result && i < 8; i++) {
        snprintf(folder, sizeof folder, ROOT "/mnt/usb%d", i);
        result = scan(folder, 0, &seen, &wrong);
    }
    if (!result) result = scan(ROOT "/mnt/ext0", 0, &seen, &wrong);
    if (!result) result = scan(ROOT "/data", 0, &seen, &wrong);
    if (!result) {
        if (wrong) say("il programma e' compilato per un'altra versione del disco");
        else if (seen) say("nessuna ISO di Skylanders: Giants leggibile");
        else say("nessuna ISO trovata: mettila su una chiavetta exFAT o in /data/giants-iso");
    }
    return result == 1 ? 0 : 1;
}
