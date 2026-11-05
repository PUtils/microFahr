/* The runner inside every program mfc builds: nanoFahr's machine, and a small host. mfc copies this executable and adds the program's bytecode to the end, so
   the result runs by itself. The program is still inside the sandbox, as it would be under any host, and this host offers it only these capabilities:

     1  hostio: write the input bytes to stdout. Returns how many were written.
     2  hostio: read up to the output limit from stdin. Returns how many were read.

   Built with MF_WINDOW, for programs that ask for a window, it also offers the three in mfwindow.h. That build links raylib, so a program that only prints does not carry it.

   Exit status is the program's own, modulo 256. If it does not halt, a message goes to stderr and the status is 125 for a refused file and 126 for a trap.
   Status 2 means this file itself could not be read. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nf_vm.h"
#include "nf_file.h"
#include "mfrun.h"
#ifdef MF_WINDOW
#include "mfwindow.h"
#endif

#define TABLE_LEN 16

#if defined(__APPLE__)
extern int _NSGetExecutablePath(char *buf, uint32_t *size);
#endif

/* word_host
 *
 *   static uint64_t word_host(void *ctx, uint32_t cap, uint64_t a0, uint64_t a1);
 *
 * Answers a word call. Only opening a window is one, so without a window the machine never reaches this.
 *
 * Parameters
 *   ctx    - unused
 *   cap    - the capability
 *   a0, a1 - the arguments
 *
 * Return value
 *   The answer, or 0.
 */
static uint64_t word_host(void *ctx, uint32_t cap, uint64_t a0, uint64_t a1)
{
    (void)ctx;
    (void)cap;
    (void)a0;
    (void)a1;
#ifdef MF_WINDOW
    if (cap == MF_CAP_WINDOW_OPEN) {
        return mf_window_open(a0, a1);
    }
#endif
    return 0;
}

/* byte_host
 *
 *   static uint64_t byte_host(void *ctx, uint32_t cap, uint64_t arg, uint8_t *buf, uint64_t in_len, uint64_t out_limit, uint64_t *out_len);
 *
 * Answers a byte call: writing to stdout, reading from stdin, and the window's.
 *
 * Parameters
 *   ctx       - unused
 *   cap       - the capability
 *   arg       - unused
 *   buf       - the machine's I/O buffer
 *   in_len    - how many bytes the program sent
 *   out_limit - how many it can take back
 *   out_len   - receives how many it is given
 *
 * Return value
 *   How many bytes moved.
 */
static uint64_t byte_host(void *ctx, uint32_t cap, uint64_t arg, uint8_t *buf, uint64_t in_len, uint64_t out_limit, uint64_t *out_len)
{
    (void)ctx;
    (void)arg;
    *out_len = 0;
    if (cap == 1) {
        size_t n = fwrite(buf, 1, (size_t)in_len, stdout);
        fflush(stdout);
        return (uint64_t)n;
    }
    if (cap == 2) {
        size_t n = fread(buf, 1, (size_t)out_limit, stdin);
        *out_len = (uint64_t)n;
        return (uint64_t)n;
    }
#ifdef MF_WINDOW
    if (cap == MF_CAP_WINDOW_SHOW) {
        return mf_window_show(buf, in_len);
    }
    if (cap == MF_CAP_POLL_EVENT) {
        return mf_poll_event(buf, out_limit, out_len);
    }
#endif
    return 0;
}

/* status_name
 *
 *   static const char *status_name(uint32_t s);
 *
 * Words a way of stopping.
 *
 * Parameters
 *   s - the machine's status
 *
 * Return value
 *   A description.
 */
static const char *status_name(uint32_t s)
{
    switch (s) {
    case NF_TRAP_BAD_PC: return "jump outside the code";
    case NF_TRAP_ILLEGAL: return "illegal instruction";
    case NF_TRAP_MEM_FAULT: return "memory access out of bounds, which can be the stack running out";
    case NF_TRAP_DIV_ZERO: return "division by zero";
    case NF_TRAP_BAD_CAP: return "capability not held";
    case NF_OUT_OF_FUEL: return "out of fuel";
    case NF_TRAP_IO_TOO_LARGE: return "transfer larger than the I/O buffer";
    case NF_TRAP_HOST_FAULT: return "host fault";
    default: return "unknown status";
    }
}

/* read_self
 *
 *   static uint8_t *read_self(const char *argv0, uint64_t *len);
 *
 * Reads this executable into memory, where the program is.
 *
 * Parameters
 *   argv0 - how it was started, used where the system cannot say where it is
 *   len   - receives its length
 *
 * Return value
 *   The bytes, or NULL after saying why.
 */
static uint8_t *read_self(const char *argv0, uint64_t *len)
{
    static char path[4096];
    FILE *f = NULL;
    uint8_t *bytes;
    size_t room = 1 << 20;
    size_t have = 0;
#if defined(__APPLE__)
    uint32_t size = sizeof path;
    if (_NSGetExecutablePath(path, &size) == 0) {
        f = fopen(path, "rb");
    }
#elif defined(__linux__)
    f = fopen("/proc/self/exe", "rb");
#endif
    if (f == NULL) {
        f = fopen(argv0, "rb");
    }
    if (f == NULL) {
        fprintf(stderr, "%s: cannot read this program's own file\n", argv0);
        return NULL;
    }
    bytes = malloc(room);
    for (;;) {
        size_t got;
        if (bytes == NULL) {
            fprintf(stderr, "%s: out of memory\n", argv0);
            fclose(f);
            return NULL;
        }
        got = fread(bytes + have, 1, room - have, f);
        have = have + got;
        if (got == 0) {
            break;
        }
        if (have == room) {
            room = room * 2;
            bytes = realloc(bytes, room);
        }
    }
    fclose(f);
    *len = (uint64_t)have;
    return bytes;
}

/* main
 *
 *   int main(int argc, char **argv);
 *
 * Finds the bytecode at the end of this file, loads it the way nf_file.h describes, and runs it.
 *
 * Parameters
 *   argc - unused
 *   argv - only its first, for messages
 *
 * Return value
 *   The program's exit code, or one of the statuses at the top of this file.
 */
int main(int argc, char **argv)
{
    uint8_t allow[TABLE_LEN];
    uint8_t granted[TABLE_LEN];
    nf_limits lim;
    nf_image img;
    nf_prog p;
    nf_state s;
    uint8_t *self;
    const uint8_t *file;
    uint64_t self_len;
    uint64_t len = 0;
    int r;
    int i;
    (void)argc;
    self = read_self(argv[0], &self_len);
    if (self == NULL) {
        return 2;
    }
    if (self_len < MF_TRAILER || memcmp(self + self_len - 8, MF_MAGIC, 8) != 0) {
        fprintf(stderr, "%s: holds no program. This is the runner mfc builds programs from.\n", argv[0]);
        return 125;
    }
    for (i = 0; i < 8; i = i + 1) {
        len = len | ((uint64_t)self[self_len - MF_TRAILER + (uint64_t)i] << (8 * i));
    }
    if (len > self_len - MF_TRAILER) {
        fprintf(stderr, "%s: refused: the program's length is wrong\n", argv[0]);
        return 125;
    }
    file = self + self_len - MF_TRAILER - len;
    memset(allow, 0, sizeof allow);
    allow[1] = 1;
    allow[2] = 1;
#ifdef MF_WINDOW
    allow[MF_CAP_WINDOW_OPEN] = 1;
    allow[MF_CAP_WINDOW_SHOW] = 1;
    allow[MF_CAP_POLL_EVENT] = 1;
#endif
    lim.max_code = 0xffffffffffffffffULL;
    lim.max_mem = 1ULL << 32;
    lim.max_io = 1ULL << 32;
    lim.max_caps = TABLE_LEN;
    lim.allow_modules = NF_MODULES_BUILT;
    r = nf_parse(file, len, &lim, &img);
    if (r != NF_FILE_OK) {
        fprintf(stderr, "%s: refused: its bytecode is not valid (%d)\n", argv[0], r);
        return 125;
    }
    r = nf_grant(file, &img, allow, granted, TABLE_LEN);
    if (r != NF_FILE_OK) {
        fprintf(stderr, "%s: refused: it requests a capability this host does not offer\n", argv[0]);
        return 125;
    }
    p.code = file + img.code_off;
    p.code_len = img.code_len;
    p.mem = img.mem_size != 0 ? malloc((size_t)img.mem_size) : NULL;
    p.mem_size = img.mem_size;
    p.granted = granted;
    p.granted_len = TABLE_LEN;
    p.host = word_host;
    p.host_ctx = NULL;
    p.host_io = byte_host;
    p.io_buf = img.io_cap != 0 ? malloc((size_t)img.io_cap) : NULL;
    p.io_cap = img.io_cap;
    p.modules = img.modules;
    if ((img.mem_size != 0 && p.mem == NULL) || (img.io_cap != 0 && p.io_buf == NULL)) {
        fprintf(stderr, "%s: out of memory\n", argv[0]);
        return 2;
    }
    nf_init_mem(file, &img, p.mem);
    for (i = 0; i < NF_NUM_REGS; i = i + 1) {
        s.regs[i] = 0;
    }
    s.pc = 0;
    /* An ordinary program runs until it stops. A host running someone else's code would set a limit. */
    s.fuel = 0xffffffffffffffffULL;
    s.halt_code = 0;
    s.status = NF_RUNNING;
    r = nf_check(&p, &s);
    if (r != NF_CHECK_OK) {
        fprintf(stderr, "%s: the startup check refused this layout: %d\n", argv[0], r);
        return 2;
    }
    while (s.status == NF_RUNNING) {
        nf_step(&p, &s);
    }
#ifdef MF_WINDOW
    mf_window_close();
#endif
    if (s.status == NF_HALTED) {
        return (int)(s.halt_code & 255);
    }
    fprintf(stderr, "%s: stopped at instruction %llu: %s\n", argv[0], (unsigned long long)s.pc, status_name(s.status));
    return 126;
}
