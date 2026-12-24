/* The runner inside every program mfc builds: nanoFahr's runner, hol/vm/nfrun.pnk, with this file as its C side in place of nanoFahr's
   hol/vm/rt/nfrt.c. mfc copies this executable and adds the program's bytecode to the end, so the result runs by itself. nfrun.pnk loads
   the bytecode, as nanoFahr's fileScript.sml defines loading, and runs it on the VM proved in HOL4. This file reads the bytecode out of
   the executable, answers the foreign calls nfrun.pnk makes, and exits. It moves bytes and decides nothing about the file. The program is
   still inside the sandbox, as it would be under any host, and this host offers it only these capabilities:

     1  hostio: write the input bytes to stdout. Returns how many were written.
     2  hostio: read up to the output limit from stdin. Returns how many were read.
     6  hostio: fill the output with that many cryptographic random bytes from the operating system. Returns how many. It reads no input.
     7  host:   the monotonic clock in nanoseconds, from an arbitrary origin. Takes no argument.
     8  host:   the wall clock in nanoseconds since the Unix epoch. Takes no argument.
     9  hostio: the command-line arguments, as a count then each argument's length and bytes padded to a word. A first call with no room returns the total length.
    10  hostio: files, under one call whose argument word chooses the operation: open, read, write, seek, stat, mkdir, exists and remove. It is off unless MFRUN_FS_ROOT names a directory; then every path is taken within that directory and may not escape it. Returns a handle or a count when it works, or minus an error code.
    11  hostio: TCP sockets, under one call whose argument word chooses the operation: connect, send, recv, close, bind, listen and accept. It is off unless MFRUN_NET_CONNECT or MFRUN_NET_LISTEN names allowed endpoints; connect is checked against MFRUN_NET_CONNECT (host:port list) and bind against MFRUN_NET_LISTEN (port list), and MFRUN_NET_LIMIT caps how many sockets are open at once. Returns a handle or a count when it works, or minus a net error code.
    12  hostio: UDP datagrams, under one call whose argument word chooses the operation: bind, sendto, recvfrom and close. It is gated by the same MFRUN_NET_* settings as capability 11. A datagram carries its peer address alongside its payload in the I/O buffer.

   Built with MF_WINDOW, for programs that ask for a window, it also offers the three in mfwindow.h. That build links raylib, so a program that only prints does not carry it.
   Built with MF_DRAW, for programs that render through FahrGPU, it also offers capability 14 in mfdraw.h: the guest hands it a FahrGPU command buffer, the host checks it, rasterises it and writes the frame as a PPM. That build links fahrdraw, so a program that only prints does not carry it.

   Exit status is the program's own, modulo 256. If it does not halt, a message goes to stderr and the status is 125 for a refused file and 126 for a trap.
   Status 2 means this file itself could not be read, or the program does not fit in memory. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <time.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include "mfrun.h"
#ifdef MF_WINDOW
#include "mfwindow.h"
#endif
#ifdef MF_DRAW
#include "mfdraw.h"
#endif

#define TABLE_LEN 16
#define MF_CAP_ENTROPY 6
#define MF_CAP_CLOCK_MONO 7
#define MF_CAP_CLOCK_WALL 8
#define MF_CAP_ARGS 9
#define MF_CAP_FS 10
#define MF_CAP_NET_TCP 11
#define MF_CAP_NET_UDP 12
#define FS_MAX_HANDLES 256
#define FS_INFO_LEN 17
#define NET_MAX_HANDLES 256
#define NET_LIMIT_DEFAULT 64
#define NET_DGRAM_MAX 65536

/* send with SIGPIPE suppressed where the flag exists; SO_NOSIGPIPE and a global ignore cover the rest. */
#ifdef MSG_NOSIGNAL
#define NET_SEND_FLAGS MSG_NOSIGNAL
#else
#define NET_SEND_FLAGS 0
#endif
#define MODULES_BUILT 1ULL
#define MIB (1ULL << 20)
#define STACK_BYTES (64 * MIB)

/* Set when nfrun.pnk was compiled by cake with TOPADDR fixed, as the Makefile does without nanoFahr's compiled runner: the heap must reach it. */
#ifndef MF_TOP_BYTES
#define MF_TOP_BYTES 0
#endif

#if defined(__APPLE__)
extern int _NSGetExecutablePath(char *buf, uint32_t *size);
#endif

extern void cml_main(void);
extern void *cml_heap;
extern void *cml_stack;
extern void *cml_stackend;

static const char *self_name;
static const uint8_t *file;
static uint64_t file_len;
static uint8_t allow[TABLE_LEN];
static int self_argc;
static char **self_argv;
static int fs_fd[FS_MAX_HANDLES];
static char fs_root[PATH_MAX];
static int fs_enabled;
static int net_fd[NET_MAX_HANDLES];
static int net_open;
static int net_limit;
static int net_enabled;
static const char *net_connect_list;
static const char *net_listen_list;

/* put64
 *
 *   static void put64(unsigned char *p, uint64_t v);
 *
 * Writes a word as 8 little-endian bytes.
 *
 * Parameters
 *   p - where
 *   v - the word
 *
 * Return value
 *   None.
 */
static void put64(unsigned char *p, uint64_t v)
{
    int i;
    for (i = 0; i < 8; i = i + 1) {
        p[i] = (unsigned char)(v >> (8 * i));
    }
}

/* get64
 *
 *   static uint64_t get64(const unsigned char *p);
 *
 * Reads a word from 8 little-endian bytes.
 *
 * Parameters
 *   p - where
 *
 * Return value
 *   The word.
 */
static uint64_t get64(const unsigned char *p)
{
    uint64_t v = 0;
    int i;
    for (i = 7; i >= 0; i = i - 1) {
        v = (v << 8) | p[i];
    }
    return v;
}

/* stop
 *
 *   static void stop(int status);
 *
 * Closes the window, if there is one, and exits.
 *
 * Parameters
 *   status - the exit status
 *
 * Return value
 *   Does not return.
 */
static void stop(int status)
{
    fflush(stdout);
#ifdef MF_WINDOW
    mf_window_close();
#endif
    exit(status);
}

/* ffiargs
 *
 *   void ffiargs(unsigned char *c, long clen, unsigned char *a, long alen);
 *
 * nfrun.pnk's @args: the fuel, the loader's limits, and the lengths of the file and the allow table, one word each. An ordinary program
 * runs until it stops, so the fuel is all there is. A host running someone else's code would set a limit.
 *
 * Parameters
 *   c, clen - unused
 *   a       - the 64 bytes to fill
 *   alen    - their length
 *
 * Return value
 *   None.
 */
void ffiargs(unsigned char *c, long clen, unsigned char *a, long alen)
{
    (void)c;
    (void)clen;
    if (alen != 64) {
        stop(2);
    }
    put64(a, ~0ULL);
    put64(a + 8, ~0ULL);
    put64(a + 16, 1ULL << 32);
    put64(a + 24, 1ULL << 32);
    put64(a + 32, TABLE_LEN);
    put64(a + 40, MODULES_BUILT);
    put64(a + 48, file_len);
    put64(a + 56, TABLE_LEN);
}

/* ffiallow
 *
 *   void ffiallow(unsigned char *c, long clen, unsigned char *a, long alen);
 *
 * nfrun.pnk's @allow: one byte per capability, nonzero when this host offers it.
 *
 * Parameters
 *   c, clen - unused
 *   a       - the table to fill
 *   alen    - its length
 *
 * Return value
 *   None.
 */
void ffiallow(unsigned char *c, long clen, unsigned char *a, long alen)
{
    (void)c;
    (void)clen;
    if (alen != TABLE_LEN) {
        stop(2);
    }
    memcpy(a, allow, TABLE_LEN);
}

/* ffifile
 *
 *   void ffifile(unsigned char *c, long clen, unsigned char *a, long alen);
 *
 * nfrun.pnk's @file: the bytecode.
 *
 * Parameters
 *   c, clen - unused
 *   a       - where it goes
 *   alen    - its length
 *
 * Return value
 *   None.
 */
void ffifile(unsigned char *c, long clen, unsigned char *a, long alen)
{
    (void)c;
    (void)clen;
    if ((uint64_t)alen != file_len) {
        stop(2);
    }
    memcpy(a, file, (size_t)file_len);
}

/* parse_error
 *
 *   static const char *parse_error(uint64_t r);
 *
 * Words a reason the loader refused the bytecode, numbered as in nanoFahr's tools/nf_file.h.
 *
 * Parameters
 *   r - the reason
 *
 * Return value
 *   A description.
 */
static const char *parse_error(uint64_t r)
{
    switch (r) {
    case 1: return "shorter than a header";
    case 2: return "not nanoFahr bytecode";
    case 3: return "a version this runner cannot run";
    case 4: return "asks for more than the limits allow";
    case 5: return "more data than memory";
    case 6: return "its sections do not fill the bytecode exactly";
    case 7: return "its capabilities are not strictly increasing";
    case 8: return "it requests a capability this host does not offer";
    case 9: return "it needs a module this host does not offer";
    default: return "unknown error";
    }
}

/* status_name
 *
 *   static const char *status_name(uint64_t s);
 *
 * Words a way of stopping.
 *
 * Parameters
 *   s - the machine's status
 *
 * Return value
 *   A description.
 */
static const char *status_name(uint64_t s)
{
    switch (s) {
    case 2: return "jump outside the code";
    case 3: return "illegal instruction";
    case 4: return "memory access out of bounds, which can be the stack running out";
    case 5: return "division by zero";
    case 6: return "capability not held";
    case 7: return "out of fuel";
    case 8: return "transfer larger than the I/O buffer";
    case 9: return "host fault";
    default: return "unknown status";
    }
}

/* ffidone
 *
 *   void ffidone(unsigned char *c, long clen, unsigned char *a, long alen);
 *
 * nfrun.pnk's @done, its last call: how the program ended, or why it never ran. Exits with the status at the top of this file.
 *
 * Parameters
 *   c     - four words: 0, the status, the halt value and the pc after a run; 1 and the reason for a refusal; 2 when it does not fit
 *   clen  - their length
 *   a     - unused
 *   alen  - unused
 *
 * Return value
 *   Does not return.
 */
void ffidone(unsigned char *c, long clen, unsigned char *a, long alen)
{
    uint64_t kind;
    uint64_t x;
    (void)a;
    (void)alen;
    if (clen != 32) {
        stop(2);
    }
    kind = get64(c);
    x = get64(c + 8);
    fflush(stdout);
    if (kind == 0 && x == 1) {
        stop((int)(get64(c + 16) & 255));
    }
    if (kind == 0) {
        fprintf(stderr, "%s: stopped at instruction %llu: %s\n", self_name, (unsigned long long)get64(c + 24), status_name(x));
        stop(126);
    }
    if (kind == 1) {
        fprintf(stderr, "%s: refused: %s\n", self_name, parse_error(x));
        stop(125);
    }
    fprintf(stderr, "%s: out of memory: the program does not fit in this runner's heap\n", self_name);
    stop(2);
}

/* clock_ns
 *
 *   static uint64_t clock_ns(clockid_t id);
 *
 * The named clock in nanoseconds: monotonic from an arbitrary origin, or real time since the Unix epoch.
 *
 * Parameters
 *   id - which clock, CLOCK_MONOTONIC or CLOCK_REALTIME
 *
 * Return value
 *   The clock's reading in nanoseconds.
 */
static uint64_t clock_ns(clockid_t id)
{
    struct timespec ts;
    if (clock_gettime(id, &ts) != 0) {
        stop(2);
    }
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

/* ffihost
 *
 *   void ffihost(unsigned char *c, long clen, unsigned char *a, long alen);
 *
 * nfrun.pnk's @host, a word call: the monotonic and wall clocks, and opening a window. The machine never reaches this with a capability it did not grant.
 *
 * Parameters
 *   c    - three words: the capability and the two arguments
 *   clen - their length
 *   a    - the word answered
 *   alen - its length
 *
 * Return value
 *   None.
 */
void ffihost(unsigned char *c, long clen, unsigned char *a, long alen)
{
    uint64_t cap;
    uint64_t ret = 0;
    if (clen != 24 || alen != 8) {
        stop(2);
    }
    cap = get64(c);
    if (cap == MF_CAP_CLOCK_MONO) {
        ret = clock_ns(CLOCK_MONOTONIC);
    } else if (cap == MF_CAP_CLOCK_WALL) {
        ret = clock_ns(CLOCK_REALTIME);
    }
#ifdef MF_WINDOW
    else if (cap == MF_CAP_WINDOW_OPEN) {
        ret = mf_window_open(get64(c + 8), get64(c + 16));
    }
#endif
    put64(a, ret);
}

/* fs_err
 *
 *   static int64_t fs_err(void);
 *
 * The current errno as one of the file capability's error codes, a negative number the program reads
 * back as a FileError. A code it does not name becomes other(code).
 *
 * Parameters
 *   None.
 *
 * Return value
 *   The negative error code.
 */
static int64_t fs_err(void)
{
    switch (errno) {
    case ENOENT:  return -1;
    case EACCES:  return -2;
    case EPERM:   return -3;
    case EEXIST:  return -4;
    case EISDIR:  return -5;
    case ENOTDIR: return -6;
    case EBADF:   return -7;
    case EMFILE:
    case ENFILE:  return -9;
    case EFBIG:
    case ENOSPC:
    case EOVERFLOW: return -10;
    default:      return -(1000 + (int64_t)(errno & 0xffff));
    }
}

/* fs_resolve
 *
 *   static int64_t fs_resolve(const uint8_t *p, uint64_t plen, char *out);
 *
 * Turns a path the program gave into one under the sandbox root, written to out (PATH_MAX bytes). The
 * path is taken within the root, so a leading slash, a ".." component or an embedded zero is refused.
 * This is the interim sandbox; the access policy from fahr.config supersedes it once the launcher
 * passes it through.
 *
 * Parameters
 *   p    - the path bytes
 *   plen - how many
 *   out  - PATH_MAX bytes for the resolved path
 *
 * Return value
 *   0 on success, or a negative error code.
 */
static int64_t fs_resolve(const uint8_t *p, uint64_t plen, char *out)
{
    uint64_t i;
    char rel[PATH_MAX];
    const char *s;
    int rn;
    if (plen == 0 || plen >= (uint64_t)sizeof(rel)) {
        return -1;
    }
    for (i = 0; i < plen; i = i + 1) {
        if (p[i] == 0) {
            return -1;
        }
        rel[i] = (char)p[i];
    }
    rel[plen] = 0;
    if (rel[0] == '/') {
        return -2;
    }
    s = rel;
    while (*s != 0) {
        if ((s == rel || s[-1] == '/') && s[0] == '.' && s[1] == '.' && (s[2] == '/' || s[2] == 0)) {
            return -2;
        }
        s = s + 1;
    }
    rn = snprintf(out, PATH_MAX, "%s/%s", fs_root, rel);
    if (rn < 0 || rn >= PATH_MAX) {
        return -1;
    }
    return 0;
}

/* fs_alloc
 *
 *   static int64_t fs_alloc(int fd);
 *
 * Puts an open file descriptor in the handle table and returns its handle, or refuses when the table
 * is full.
 *
 * Parameters
 *   fd - the open descriptor
 *
 * Return value
 *   The handle, or -9 when no slot is free.
 */
static int64_t fs_alloc(int fd)
{
    int i;
    for (i = 0; i < FS_MAX_HANDLES; i = i + 1) {
        if (fs_fd[i] < 0) {
            fs_fd[i] = fd;
            return i;
        }
    }
    return -9;
}

/* fs_get
 *
 *   static int fs_get(uint32_t handle);
 *
 * The descriptor an open handle names, or -1 when the handle names no open file.
 *
 * Parameters
 *   handle - the handle
 *
 * Return value
 *   The descriptor, or -1.
 */
static int fs_get(uint32_t handle)
{
    if (handle >= (uint32_t)FS_MAX_HANDLES) {
        return -1;
    }
    return fs_fd[handle];
}

/* fs_open
 *
 *   static int64_t fs_open(const uint8_t *p, uint64_t plen, uint32_t flags);
 *
 * Opens the path within the sandbox and returns a handle. The flag bits are 1 read, 2 write, 4 append,
 * 8 create, 16 truncate and 32 new (create and fail if it exists).
 *
 * Parameters
 *   p     - the path bytes
 *   plen  - how many
 *   flags - the open-mode bits
 *
 * Return value
 *   A handle, or a negative error code.
 */
static int64_t fs_open(const uint8_t *p, uint64_t plen, uint32_t flags)
{
    char path[PATH_MAX];
    int of;
    int fd;
    int64_t h;
    int64_t e = fs_resolve(p, plen, path);
    if (e < 0) {
        return e;
    }
    if ((flags & 1) && (flags & 2)) {
        of = O_RDWR;
    } else if (flags & 2) {
        of = O_WRONLY;
    } else {
        of = O_RDONLY;
    }
    if (flags & 4) { of = of | O_APPEND; }
    if (flags & 8) { of = of | O_CREAT; }
    if (flags & 16) { of = of | O_TRUNC; }
    if (flags & 32) { of = of | O_CREAT | O_EXCL; }
    fd = open(path, of, 0644);
    if (fd < 0) {
        return fs_err();
    }
    h = fs_alloc(fd);
    if (h < 0) {
        close(fd);
        return h;
    }
    return h;
}

/* fs_close
 *
 *   static int64_t fs_close(uint32_t handle);
 *
 * Closes an open handle and frees its slot.
 *
 * Parameters
 *   handle - the handle
 *
 * Return value
 *   0 on success, or a negative error code.
 */
static int64_t fs_close(uint32_t handle)
{
    int fd = fs_get(handle);
    if (fd < 0) {
        return -7;
    }
    fs_fd[handle] = -1;
    if (close(fd) < 0) {
        return fs_err();
    }
    return 0;
}

/* fs_read
 *
 *   static int64_t fs_read(uint32_t handle, uint8_t *out, uint64_t lim, uint64_t *np);
 *
 * Reads up to the output limit from an open handle into out, and reports how many bytes it wrote.
 *
 * Parameters
 *   handle - the handle
 *   out    - where the bytes go
 *   lim    - the output limit
 *   np     - set to how many bytes were written
 *
 * Return value
 *   The bytes read, 0 at end of file, or a negative error code.
 */
static int64_t fs_read(uint32_t handle, uint8_t *out, uint64_t lim, uint64_t *np)
{
    int fd = fs_get(handle);
    ssize_t got;
    if (fd < 0) {
        return -7;
    }
    got = read(fd, out, (size_t)lim);
    if (got < 0) {
        return fs_err();
    }
    *np = (uint64_t)got;
    return (int64_t)got;
}

/* fs_write
 *
 *   static int64_t fs_write(uint32_t handle, const uint8_t *inp, uint64_t inlen);
 *
 * Writes the input bytes to an open handle.
 *
 * Parameters
 *   handle - the handle
 *   inp    - the bytes
 *   inlen  - how many
 *
 * Return value
 *   The bytes written, or a negative error code.
 */
static int64_t fs_write(uint32_t handle, const uint8_t *inp, uint64_t inlen)
{
    int fd = fs_get(handle);
    ssize_t put;
    if (fd < 0) {
        return -7;
    }
    put = write(fd, inp, (size_t)inlen);
    if (put < 0) {
        return fs_err();
    }
    return (int64_t)put;
}

/* fs_seek
 *
 *   static int64_t fs_seek(uint32_t handle, const uint8_t *inp, uint64_t inlen, uint32_t whence);
 *
 * Moves an open handle's position. The input is the signed offset as eight little-endian bytes, and
 * whence is 0 from the start, 1 from the current position or 2 from the end.
 *
 * Parameters
 *   handle - the handle
 *   inp    - the eight offset bytes
 *   inlen  - how many bytes were given
 *   whence - where the offset is measured from
 *
 * Return value
 *   The new position, or a negative error code.
 */
static int64_t fs_seek(uint32_t handle, const uint8_t *inp, uint64_t inlen, uint32_t whence)
{
    int fd = fs_get(handle);
    int w;
    off_t pos;
    int64_t off;
    if (fd < 0) {
        return -7;
    }
    if (inlen < 8) {
        return -1;
    }
    off = (int64_t)get64(inp);
    if (whence == 1) {
        w = SEEK_CUR;
    } else if (whence == 2) {
        w = SEEK_END;
    } else {
        w = SEEK_SET;
    }
    pos = lseek(fd, (off_t)off, w);
    if (pos < 0) {
        return fs_err();
    }
    return (int64_t)pos;
}

/* fs_stat
 *
 *   static int64_t fs_stat(const uint8_t *p, uint64_t plen, uint8_t *out, uint64_t lim, uint64_t *np);
 *
 * Writes a path's information as the blob [size: 8 bytes][isDir: 1 byte][mtime: 8 bytes], all
 * little-endian, when the output has room, and reports the blob's length so a first call with no room
 * can size the buffer.
 *
 * Parameters
 *   p    - the path bytes
 *   plen - how many
 *   out  - where the blob goes
 *   lim  - the output limit
 *   np   - set to how many bytes were written
 *
 * Return value
 *   The blob's length, or a negative error code.
 */
static int64_t fs_stat(const uint8_t *p, uint64_t plen, uint8_t *out, uint64_t lim, uint64_t *np)
{
    char path[PATH_MAX];
    struct stat st;
    int64_t e = fs_resolve(p, plen, path);
    if (e < 0) {
        return e;
    }
    if (stat(path, &st) < 0) {
        return fs_err();
    }
    if (lim >= FS_INFO_LEN) {
        put64(out, (uint64_t)st.st_size);
        out[8] = S_ISDIR(st.st_mode) ? 1 : 0;
        put64(out + 9, (uint64_t)st.st_mtime);
        *np = FS_INFO_LEN;
    }
    return FS_INFO_LEN;
}

/* fs_mkdir
 *
 *   static int64_t fs_mkdir(const uint8_t *p, uint64_t plen);
 *
 * Makes a directory within the sandbox.
 *
 * Parameters
 *   p    - the path bytes
 *   plen - how many
 *
 * Return value
 *   0 on success, or a negative error code.
 */
static int64_t fs_mkdir(const uint8_t *p, uint64_t plen)
{
    char path[PATH_MAX];
    int64_t e = fs_resolve(p, plen, path);
    if (e < 0) {
        return e;
    }
    if (mkdir(path, 0755) < 0) {
        return fs_err();
    }
    return 0;
}

/* fs_exists
 *
 *   static int64_t fs_exists(const uint8_t *p, uint64_t plen);
 *
 * Whether a path exists within the sandbox.
 *
 * Parameters
 *   p    - the path bytes
 *   plen - how many
 *
 * Return value
 *   1 when it exists, 0 when it does not, or a negative error code for any other trouble.
 */
static int64_t fs_exists(const uint8_t *p, uint64_t plen)
{
    char path[PATH_MAX];
    struct stat st;
    int64_t e = fs_resolve(p, plen, path);
    if (e < 0) {
        return e;
    }
    if (stat(path, &st) == 0) {
        return 1;
    }
    if (errno == ENOENT) {
        return 0;
    }
    return fs_err();
}

/* fs_remove
 *
 *   static int64_t fs_remove(const uint8_t *p, uint64_t plen);
 *
 * Removes a file or an empty directory within the sandbox.
 *
 * Parameters
 *   p    - the path bytes
 *   plen - how many
 *
 * Return value
 *   0 on success, or a negative error code.
 */
static int64_t fs_remove(const uint8_t *p, uint64_t plen)
{
    char path[PATH_MAX];
    int64_t e = fs_resolve(p, plen, path);
    if (e < 0) {
        return e;
    }
    if (remove(path) < 0) {
        return fs_err();
    }
    return 0;
}

/* fs_dispatch
 *
 *   static int64_t fs_dispatch(uint64_t arg, const uint8_t *inp, uint64_t inlen, uint8_t *out, uint64_t lim, uint64_t *np);
 *
 * Runs one file operation. The argument word is op | flags << 8 | handle << 16: its low byte chooses
 * the operation, the next byte carries the open-mode or whence bits, and the rest is an open handle.
 *
 * Parameters
 *   arg   - the operation word
 *   inp   - the input bytes (a path, the data to write, or a seek offset)
 *   inlen - how many
 *   out   - where output bytes go (data read, or a stat blob)
 *   lim   - the output limit
 *   np    - set to how many output bytes were written
 *
 * Return value
 *   A handle or a count when it works, or a negative error code.
 */
static int64_t fs_dispatch(uint64_t arg, const uint8_t *inp, uint64_t inlen, uint8_t *out, uint64_t lim, uint64_t *np)
{
    uint32_t op = (uint32_t)(arg & 0xff);
    uint32_t flags = (uint32_t)((arg >> 8) & 0xff);
    uint32_t handle = (uint32_t)((arg >> 16) & 0xffffffff);
    *np = 0;
    if (!fs_enabled) {
        return -2;
    }
    switch (op) {
    case 1:  return fs_open(inp, inlen, flags);
    case 2:  return fs_close(handle);
    case 3:  return fs_read(handle, out, lim, np);
    case 4:  return fs_write(handle, inp, inlen);
    case 5:  return fs_seek(handle, inp, inlen, flags);
    case 6:  return fs_stat(inp, inlen, out, lim, np);
    case 7:  return fs_mkdir(inp, inlen);
    case 8:  return fs_exists(inp, inlen);
    case 9:  return fs_remove(inp, inlen);
    default: return -(1000 + (int64_t)op);
    }
}

/* net_err
 *
 *   static int64_t net_err(void);
 *
 * The current errno as one of the net capabilities' error codes, a negative number the program reads
 * back as a NetError. A code it does not name becomes other(code).
 *
 * Parameters
 *   None.
 *
 * Return value
 *   The negative error code.
 */
static int64_t net_err(void)
{
    switch (errno) {
    case ECONNREFUSED: return -1;
    case ENETUNREACH:
    case EHOSTUNREACH: return -2;
    case EACCES:
    case EPERM:        return -3;
    case ECONNRESET:   return -4;
    case EPIPE:        return -5;
    case ETIMEDOUT:    return -6;
    case EAGAIN:
#if defined(EWOULDBLOCK) && EWOULDBLOCK != EAGAIN
    case EWOULDBLOCK:
#endif
                       return -7;
    case EADDRINUSE:   return -8;
    case EMFILE:
    case ENFILE:       return -9;
    case EMSGSIZE:     return -10;
    case EADDRNOTAVAIL:
    case EAFNOSUPPORT: return -11;
    default:           return -(1000 + (int64_t)(errno & 0xffff));
    }
}

/* net_portof
 *
 *   static uint16_t net_portof(const struct sockaddr_storage *ss);
 *
 * The port a resolved address holds, in host byte order.
 *
 * Parameters
 *   ss - the address
 *
 * Return value
 *   The port.
 */
static uint16_t net_portof(const struct sockaddr_storage *ss)
{
    if (ss->ss_family == AF_INET6) {
        return ntohs(((const struct sockaddr_in6 *)ss)->sin6_port);
    }
    return ntohs(((const struct sockaddr_in *)ss)->sin_port);
}

/* net_parse_addr
 *
 *   static int64_t net_parse_addr(const uint8_t *p, uint64_t plen, struct sockaddr_storage *ss, socklen_t *slen, uint64_t *blen);
 *
 * Reads an address blob [family:u8][port:u16 LE][addrlen:u8][addr bytes] into a socket address. Family 4
 * is IPv4 with a 4-byte address (an 8-byte blob), family 6 is IPv6 with a 16-byte address (a 20-byte
 * blob). No name is resolved here: the address is numeric, as the net ABI requires.
 *
 * Parameters
 *   p    - the blob bytes
 *   plen - how many bytes are available
 *   ss   - the address to fill
 *   slen - set to the address's length
 *   blen - set to the blob's length, so a datagram's payload can be found past it
 *
 * Return value
 *   0 on success, or -11 for a malformed address.
 */
static int64_t net_parse_addr(const uint8_t *p, uint64_t plen, struct sockaddr_storage *ss, socklen_t *slen, uint64_t *blen)
{
    uint16_t port;
    if (plen < 4) {
        return -11;
    }
    port = (uint16_t)((uint16_t)p[1] | ((uint16_t)p[2] << 8));
    memset(ss, 0, sizeof *ss);
    if (p[0] == 4) {
        struct sockaddr_in *in = (struct sockaddr_in *)ss;
        if (p[3] != 4 || plen < 8) {
            return -11;
        }
        in->sin_family = AF_INET;
        in->sin_port = htons(port);
        memcpy(&in->sin_addr, p + 4, 4);
        *slen = (socklen_t)sizeof *in;
        *blen = 8;
        return 0;
    }
    if (p[0] == 6) {
        struct sockaddr_in6 *in6 = (struct sockaddr_in6 *)ss;
        if (p[3] != 16 || plen < 20) {
            return -11;
        }
        in6->sin6_family = AF_INET6;
        in6->sin6_port = htons(port);
        memcpy(&in6->sin6_addr, p + 4, 16);
        *slen = (socklen_t)sizeof *in6;
        *blen = 20;
        return 0;
    }
    return -11;
}

/* net_make_addr
 *
 *   static uint64_t net_make_addr(const struct sockaddr_storage *ss, uint8_t *out, uint64_t lim, uint64_t *np);
 *
 * Writes a peer address as the same blob shape net_parse_addr reads, when the output has room, and
 * reports the blob's length either way.
 *
 * Parameters
 *   ss  - the peer address
 *   out - where the blob goes
 *   lim - the output limit
 *   np  - set to how many bytes were written
 *
 * Return value
 *   The blob's length.
 */
static uint64_t net_make_addr(const struct sockaddr_storage *ss, uint8_t *out, uint64_t lim, uint64_t *np)
{
    uint16_t port = net_portof(ss);
    if (ss->ss_family == AF_INET6) {
        if (lim >= 20) {
            const struct sockaddr_in6 *in6 = (const struct sockaddr_in6 *)ss;
            out[0] = 6;
            out[1] = (uint8_t)(port & 0xff);
            out[2] = (uint8_t)(port >> 8);
            out[3] = 16;
            memcpy(out + 4, &in6->sin6_addr, 16);
            *np = 20;
        }
        return 20;
    }
    if (lim >= 8) {
        const struct sockaddr_in *in = (const struct sockaddr_in *)ss;
        out[0] = 4;
        out[1] = (uint8_t)(port & 0xff);
        out[2] = (uint8_t)(port >> 8);
        out[3] = 4;
        memcpy(out + 4, &in->sin_addr, 4);
        *np = 8;
    }
    return 8;
}

/* net_list_has
 *
 *   static int net_list_has(const char *list, const char *item);
 *
 * Whether a comma-, space- or tab-separated list names an item exactly. An empty or unset list names
 * nothing, so the default is to deny.
 *
 * Parameters
 *   list - the list, or NULL
 *   item - the item to find
 *
 * Return value
 *   1 when the list names the item, 0 when it does not.
 */
static int net_list_has(const char *list, const char *item)
{
    size_t ilen = strlen(item);
    const char *s = list;
    if (s == NULL) {
        return 0;
    }
    while (*s != '\0') {
        const char *start;
        size_t len;
        while (*s == ',' || *s == ' ' || *s == '\t') {
            s = s + 1;
        }
        start = s;
        while (*s != '\0' && *s != ',' && *s != ' ' && *s != '\t') {
            s = s + 1;
        }
        len = (size_t)(s - start);
        if (len == ilen && memcmp(start, item, len) == 0) {
            return 1;
        }
    }
    return 0;
}

/* net_hostport
 *
 *   static void net_hostport(const struct sockaddr_storage *ss, char *buf, size_t n);
 *
 * Renders an address as the "numeric-host:port" string the allowlist is matched against.
 *
 * Parameters
 *   ss  - the address
 *   buf - where the string goes
 *   n   - its capacity
 *
 * Return value
 *   None.
 */
static void net_hostport(const struct sockaddr_storage *ss, char *buf, size_t n)
{
    char host[INET6_ADDRSTRLEN];
    const void *addr;
    host[0] = '\0';
    if (ss->ss_family == AF_INET6) {
        addr = &((const struct sockaddr_in6 *)ss)->sin6_addr;
    } else {
        addr = &((const struct sockaddr_in *)ss)->sin_addr;
    }
    if (inet_ntop(ss->ss_family, addr, host, sizeof host) == NULL) {
        host[0] = '\0';
    }
    snprintf(buf, n, "%s:%u", host, (unsigned)net_portof(ss));
}

/* net_nosigpipe
 *
 *   static void net_nosigpipe(int fd);
 *
 * Keeps a write to a closed peer from raising SIGPIPE on the systems that offer the per-socket option;
 * the rest are covered by the global ignore set in main.
 *
 * Parameters
 *   fd - the socket
 *
 * Return value
 *   None.
 */
static void net_nosigpipe(int fd)
{
#ifdef SO_NOSIGPIPE
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#else
    (void)fd;
#endif
}

/* net_alloc
 *
 *   static int64_t net_alloc(int fd);
 *
 * Puts an open socket in the handle table and returns its handle, or refuses when the table is full or
 * the open-socket limit is reached.
 *
 * Parameters
 *   fd - the open socket
 *
 * Return value
 *   The handle, or -9 when no slot is free or the limit is reached.
 */
static int64_t net_alloc(int fd)
{
    int i;
    if (net_limit > 0 && net_open >= net_limit) {
        return -9;
    }
    for (i = 0; i < NET_MAX_HANDLES; i = i + 1) {
        if (net_fd[i] < 0) {
            net_fd[i] = fd;
            net_open = net_open + 1;
            return i;
        }
    }
    return -9;
}

/* net_get
 *
 *   static int net_get(uint32_t handle);
 *
 * The socket an open handle names, or -1 when the handle names no open socket.
 *
 * Parameters
 *   handle - the handle
 *
 * Return value
 *   The socket, or -1.
 */
static int net_get(uint32_t handle)
{
    if (handle >= (uint32_t)NET_MAX_HANDLES) {
        return -1;
    }
    return net_fd[handle];
}

/* net_close
 *
 *   static int64_t net_close(uint32_t handle);
 *
 * Closes an open socket handle and frees its slot.
 *
 * Parameters
 *   handle - the handle
 *
 * Return value
 *   0 on success, or a negative error code.
 */
static int64_t net_close(uint32_t handle)
{
    int fd = net_get(handle);
    if (fd < 0) {
        errno = EBADF;
        return net_err();
    }
    net_fd[handle] = -1;
    net_open = net_open - 1;
    if (close(fd) < 0) {
        return net_err();
    }
    return 0;
}

/* net_bind_socket
 *
 *   static int64_t net_bind_socket(int type, const uint8_t *inp, uint64_t inlen);
 *
 * Opens a socket of the given type, binds it to the local address the input blob names after checking
 * the port against the listen allowlist, and returns its handle. Shared by TCP bind and UDP bind.
 *
 * Parameters
 *   type  - SOCK_STREAM or SOCK_DGRAM
 *   inp   - the local address blob
 *   inlen - how many bytes
 *
 * Return value
 *   A handle, or a negative error code.
 */
static int64_t net_bind_socket(int type, const uint8_t *inp, uint64_t inlen)
{
    struct sockaddr_storage ss;
    socklen_t slen;
    uint64_t blen;
    char pb[16];
    int fd;
    int one = 1;
    int64_t h;
    int64_t e = net_parse_addr(inp, inlen, &ss, &slen, &blen);
    if (e < 0) {
        return e;
    }
    snprintf(pb, sizeof pb, "%u", (unsigned)net_portof(&ss));
    if (!net_list_has(net_listen_list, pb)) {
        return -3;
    }
    fd = socket(ss.ss_family, type, 0);
    if (fd < 0) {
        return net_err();
    }
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(fd, (struct sockaddr *)&ss, slen) < 0) {
        e = net_err();
        close(fd);
        return e;
    }
    h = net_alloc(fd);
    if (h < 0) {
        close(fd);
        return h;
    }
    return h;
}

/* net_tcp_dispatch
 *
 *   static int64_t net_tcp_dispatch(uint64_t arg, const uint8_t *inp, uint64_t inlen, uint8_t *out, uint64_t lim, uint64_t *np);
 *
 * Runs one TCP operation. The argument word is op | flags << 8 | handle << 16: its low byte chooses the
 * operation (1 connect, 2 send, 3 recv, 4 close, 5 bind, 6 listen, 7 accept) and the rest is an open
 * handle for the operations that act on one.
 *
 * Parameters
 *   arg   - the operation word
 *   inp   - the input bytes (an address blob, data to send, or a listen backlog)
 *   inlen - how many
 *   out   - where output bytes go (received data, or an accepted peer address)
 *   lim   - the output limit
 *   np    - set to how many output bytes were written
 *
 * Return value
 *   A handle or a count when it works, or a negative error code.
 */
static int64_t net_tcp_dispatch(uint64_t arg, const uint8_t *inp, uint64_t inlen, uint8_t *out, uint64_t lim, uint64_t *np)
{
    uint32_t op = (uint32_t)(arg & 0xff);
    uint32_t handle = (uint32_t)((arg >> 16) & 0xffffffff);
    struct sockaddr_storage ss;
    socklen_t slen;
    uint64_t blen;
    char hp[80];
    int fd;
    int64_t h;
    int64_t e;
    ssize_t r;
    *np = 0;
    if (!net_enabled) {
        return -3;
    }
    switch (op) {
    case 1:
        e = net_parse_addr(inp, inlen, &ss, &slen, &blen);
        if (e < 0) {
            return e;
        }
        net_hostport(&ss, hp, sizeof hp);
        if (!net_list_has(net_connect_list, hp)) {
            return -3;
        }
        fd = socket(ss.ss_family, SOCK_STREAM, 0);
        if (fd < 0) {
            return net_err();
        }
        net_nosigpipe(fd);
        if (connect(fd, (struct sockaddr *)&ss, slen) < 0) {
            e = net_err();
            close(fd);
            return e;
        }
        h = net_alloc(fd);
        if (h < 0) {
            close(fd);
            return h;
        }
        return h;
    case 2:
        fd = net_get(handle);
        if (fd < 0) {
            errno = EBADF;
            return net_err();
        }
        r = send(fd, inp, (size_t)inlen, NET_SEND_FLAGS);
        if (r < 0) {
            return net_err();
        }
        return (int64_t)r;
    case 3:
        fd = net_get(handle);
        if (fd < 0) {
            errno = EBADF;
            return net_err();
        }
        r = recv(fd, out, (size_t)lim, 0);
        if (r < 0) {
            return net_err();
        }
        *np = (uint64_t)r;
        return (int64_t)r;
    case 4:
        return net_close(handle);
    case 5:
        return net_bind_socket(SOCK_STREAM, inp, inlen);
    case 6:
        fd = net_get(handle);
        if (fd < 0) {
            errno = EBADF;
            return net_err();
        }
        {
            int backlog = 16;
            if (inlen >= 8) {
                int64_t b = (int64_t)get64(inp);
                if (b > 0 && b < 1024) {
                    backlog = (int)b;
                }
            }
            if (listen(fd, backlog) < 0) {
                return net_err();
            }
        }
        return 0;
    case 7:
        fd = net_get(handle);
        if (fd < 0) {
            errno = EBADF;
            return net_err();
        }
        {
            struct sockaddr_storage peer;
            socklen_t plen = (socklen_t)sizeof peer;
            int nfd = accept(fd, (struct sockaddr *)&peer, &plen);
            if (nfd < 0) {
                return net_err();
            }
            net_nosigpipe(nfd);
            h = net_alloc(nfd);
            if (h < 0) {
                close(nfd);
                return h;
            }
            net_make_addr(&peer, out, lim, np);
            return h;
        }
    default:
        return -(1000 + (int64_t)op);
    }
}

/* net_udp_dispatch
 *
 *   static int64_t net_udp_dispatch(uint64_t arg, const uint8_t *inp, uint64_t inlen, uint8_t *out, uint64_t lim, uint64_t *np);
 *
 * Runs one UDP operation. The argument word is op | flags << 8 | handle << 16: its low byte chooses the
 * operation (1 bind, 2 sendto, 3 recvfrom, 4 close). sendto takes [address blob][payload] as input;
 * recvfrom writes [address blob][payload] as output.
 *
 * Parameters
 *   arg   - the operation word
 *   inp   - the input bytes (a local address blob, or a peer address blob then a payload)
 *   inlen - how many
 *   out   - where output bytes go (a peer address blob then the received payload)
 *   lim   - the output limit
 *   np    - set to how many output bytes were written
 *
 * Return value
 *   A handle or a count when it works, or a negative error code.
 */
static int64_t net_udp_dispatch(uint64_t arg, const uint8_t *inp, uint64_t inlen, uint8_t *out, uint64_t lim, uint64_t *np)
{
    uint32_t op = (uint32_t)(arg & 0xff);
    uint32_t handle = (uint32_t)((arg >> 16) & 0xffffffff);
    struct sockaddr_storage ss;
    socklen_t slen;
    uint64_t blen;
    char hp[80];
    int fd;
    int64_t e;
    ssize_t r;
    *np = 0;
    if (!net_enabled) {
        return -3;
    }
    switch (op) {
    case 1:
        return net_bind_socket(SOCK_DGRAM, inp, inlen);
    case 2:
        e = net_parse_addr(inp, inlen, &ss, &slen, &blen);
        if (e < 0) {
            return e;
        }
        net_hostport(&ss, hp, sizeof hp);
        if (!net_list_has(net_connect_list, hp)) {
            return -3;
        }
        fd = net_get(handle);
        if (fd < 0) {
            errno = EBADF;
            return net_err();
        }
        r = sendto(fd, inp + blen, (size_t)(inlen - blen), NET_SEND_FLAGS, (struct sockaddr *)&ss, slen);
        if (r < 0) {
            return net_err();
        }
        return (int64_t)r;
    case 3:
        fd = net_get(handle);
        if (fd < 0) {
            errno = EBADF;
            return net_err();
        }
        {
            struct sockaddr_storage peer;
            socklen_t plen = (socklen_t)sizeof peer;
            uint8_t buf[NET_DGRAM_MAX];
            uint64_t bl;
            uint64_t need;
            r = recvfrom(fd, buf, sizeof buf, 0, (struct sockaddr *)&peer, &plen);
            if (r < 0) {
                return net_err();
            }
            bl = (peer.ss_family == AF_INET6) ? 20 : 8;
            need = bl + (uint64_t)r;
            if (need > lim) {
                return -10;
            }
            net_make_addr(&peer, out, lim, np);
            memcpy(out + bl, buf, (size_t)r);
            *np = need;
            return (int64_t)need;
        }
    case 4:
        return net_close(handle);
    default:
        return -(1000 + (int64_t)op);
    }
}

/* ffihostio
 *
 *   void ffihostio(unsigned char *c, long clen, unsigned char *a, long alen);
 *
 * nfrun.pnk's @hostio, a byte call: writing to stdout, reading from stdin, the host's entropy, the command-line arguments, and the window's.
 *
 * Parameters
 *   c    - the capability, the argument and the output limit, one word each, then the bytes the program sent
 *   clen - their length
 *   a    - the answer, then how many bytes come back, then those bytes
 *   alen - its length, 16 more than the output limit
 *
 * Return value
 *   None.
 */
void ffihostio(unsigned char *c, long clen, unsigned char *a, long alen)
{
    uint64_t cap;
    uint64_t lim;
    uint64_t in_len;
    uint64_t ret = 0;
    uint64_t n = 0;
    if (clen < 24 || alen < 16) {
        stop(2);
    }
    cap = get64(c);
    lim = get64(c + 16);
    in_len = (uint64_t)clen - 24;
    if ((uint64_t)alen - 16 < lim) {
        stop(2);
    }
    if (cap == 1) {
        ret = (uint64_t)fwrite(c + 24, 1, (size_t)in_len, stdout);
        fflush(stdout);
    } else if (cap == 2) {
        n = (uint64_t)fread(a + 16, 1, (size_t)lim, stdin);
        ret = n;
    } else if (cap == MF_CAP_ENTROPY) {
        uint64_t got = 0;
        while (got < lim) {
            size_t chunk = (size_t)(lim - got);
            if (chunk > 256) {
                chunk = 256;
            }
            if (getentropy(a + 16 + got, chunk) != 0) {
                stop(2);
            }
            got = got + chunk;
        }
        n = lim;
        ret = lim;
    } else if (cap == MF_CAP_ARGS) {
        /* The command line, from this runner's own argv past argv[0]: a count, then each argument's length and
           bytes padded up to a word, so a str value sits at each. ret is the full length; a call with too little
           room writes nothing, so the program can ask once with none to learn the length and once with enough. */
        uint64_t total = 8;
        int k;
        for (k = 1; k < self_argc; k = k + 1) {
            uint64_t blen = (uint64_t)strlen(self_argv[k]);
            total = total + 8 + ((blen + 7) & ~(uint64_t)7);
        }
        if (lim >= total) {
            uint64_t off = 8;
            put64(a + 16, (uint64_t)(self_argc - 1));
            for (k = 1; k < self_argc; k = k + 1) {
                uint64_t blen = (uint64_t)strlen(self_argv[k]);
                uint64_t pad = (blen + 7) & ~(uint64_t)7;
                put64(a + 16 + off, blen);
                off = off + 8;
                memcpy(a + 16 + off, self_argv[k], (size_t)blen);
                if (pad > blen) {
                    memset(a + 16 + off + blen, 0, (size_t)(pad - blen));
                }
                off = off + pad;
            }
            n = total;
        }
        ret = total;
    }
    else if (cap == MF_CAP_FS) {
        ret = (uint64_t)fs_dispatch(get64(c + 8), c + 24, in_len, a + 16, lim, &n);
    } else if (cap == MF_CAP_NET_TCP) {
        ret = (uint64_t)net_tcp_dispatch(get64(c + 8), c + 24, in_len, a + 16, lim, &n);
    } else if (cap == MF_CAP_NET_UDP) {
        ret = (uint64_t)net_udp_dispatch(get64(c + 8), c + 24, in_len, a + 16, lim, &n);
    }
#ifdef MF_DRAW
    else if (cap == MF_CAP_DRAW) {
        ret = mf_draw(c + 24, in_len);
    }
#endif
#ifdef MF_WINDOW
    else if (cap == MF_CAP_WINDOW_SHOW) {
        ret = mf_window_show(c + 24, in_len);
    } else if (cap == MF_CAP_POLL_EVENT) {
        ret = mf_poll_event(a + 16, lim, &n);
    }
#endif
    put64(a, ret);
    put64(a + 8, n);
}

/* cml_exit
 *
 *   void cml_exit(int arg);
 *
 * Where CakeML's runtime stops: only for lack of stack or heap, since nfrun.pnk ends through @done.
 *
 * Parameters
 *   arg - CakeML's code, 0 for an ordinary end
 *
 * Return value
 *   Does not return.
 */
void cml_exit(int arg)
{
    if (arg != 0) {
        fprintf(stderr, "%s: out of memory: the runtime stopped with code %d\n", self_name, arg);
    }
    stop(arg == 0 ? 0 : 2);
}

/* cml_err
 *
 *   void cml_err(int arg);
 *
 * The same as cml_exit.
 *
 * Parameters
 *   arg - CakeML's code
 *
 * Return value
 *   Does not return.
 */
void cml_err(int arg)
{
    cml_exit(arg);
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

/* heap_bytes
 *
 *   static uint64_t heap_bytes(void);
 *
 * How much heap nfrun.pnk gets: room for the allow table, the bytecode, the fast interpreter's table, the capability table, the I/O buffers and the program's memory,
 * as the header asks, and some to spare. The header is only read to size the heap. nfrun.pnk checks it, and asks for no more than it is given.
 *
 * Parameters
 *   None.
 *
 * Return value
 *   The size in bytes, a whole number of MiB.
 */
static uint64_t heap_bytes(void)
{
    uint64_t need = 16 * MIB + 3 * file_len; /* The table for the fast interpreter is twice the code. */
    if (file_len >= 56) {
        uint64_t mem = get64(file + 16);
        uint64_t io = get64(file + 24);
        uint64_t caps = get64(file + 32);
        /* Over these, the loader refuses the file whatever the heap. */
        if (mem <= (1ULL << 32) && io <= (1ULL << 32) && caps <= TABLE_LEN) {
            need = need + mem + 2 * io + 8 * caps;
        }
    }
    if (need < MF_TOP_BYTES) {
        need = MF_TOP_BYTES;
    }
    return (need + MIB - 1) / MIB * MIB;
}

/* main
 *
 *   int main(int argc, char **argv);
 *
 * Finds the bytecode at the end of this file and hands it to nfrun.pnk, which loads and runs it and ends the process through ffidone.
 *
 * Parameters
 *   argc - the count, for capability 9
 *   argv - argv[0] for messages, and all of them for capability 9
 *
 * Return value
 *   One of the statuses at the top of this file, when the bytecode cannot be found or the heap cannot be had.
 */
int main(int argc, char **argv)
{
    uint8_t *self;
    uint64_t self_len;
    uint64_t len = 0;
    uint64_t heap;
    int i;
    self_argc = argc;
    self_argv = argv;
    self_name = argv[0];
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
    file_len = len;
    allow[1] = 1;
    allow[2] = 1;
    allow[MF_CAP_ENTROPY] = 1;
    allow[MF_CAP_CLOCK_MONO] = 1;
    allow[MF_CAP_CLOCK_WALL] = 1;
    allow[MF_CAP_ARGS] = 1;
    {
        const char *fs_env = getenv("MFRUN_FS_ROOT");
        int fi;
        for (fi = 0; fi < FS_MAX_HANDLES; fi = fi + 1) {
            fs_fd[fi] = -1;
        }
        if (fs_env != NULL && fs_env[0] != '\0' && realpath(fs_env, fs_root) != NULL) {
            fs_enabled = 1;
            allow[MF_CAP_FS] = 1;
        }
    }
    {
        const char *connect_env = getenv("MFRUN_NET_CONNECT");
        const char *listen_env = getenv("MFRUN_NET_LISTEN");
        const char *limit_env = getenv("MFRUN_NET_LIMIT");
        int ni;
        for (ni = 0; ni < NET_MAX_HANDLES; ni = ni + 1) {
            net_fd[ni] = -1;
        }
        if (connect_env != NULL && connect_env[0] != '\0') {
            net_connect_list = connect_env;
        }
        if (listen_env != NULL && listen_env[0] != '\0') {
            net_listen_list = listen_env;
        }
        if (net_connect_list != NULL || net_listen_list != NULL) {
            net_enabled = 1;
            net_limit = NET_LIMIT_DEFAULT;
            if (limit_env != NULL && limit_env[0] != '\0') {
                long lv = strtol(limit_env, NULL, 10);
                if (lv > 0 && lv <= NET_MAX_HANDLES) {
                    net_limit = (int)lv;
                }
            }
            allow[MF_CAP_NET_TCP] = 1;
            allow[MF_CAP_NET_UDP] = 1;
            signal(SIGPIPE, SIG_IGN);
        }
    }
#ifdef MF_DRAW
    allow[MF_CAP_DRAW] = 1;
#endif
#ifdef MF_WINDOW
    allow[MF_CAP_WINDOW_OPEN] = 1;
    allow[MF_CAP_WINDOW_SHOW] = 1;
    allow[MF_CAP_POLL_EVENT] = 1;
#endif
    heap = heap_bytes();
    cml_heap = malloc((size_t)(heap + STACK_BYTES));
    if (cml_heap == NULL) {
        fprintf(stderr, "%s: out of memory\n", argv[0]);
        return 2;
    }
    cml_stack = (char *)cml_heap + heap;
    cml_stackend = (char *)cml_stack + STACK_BYTES;
    cml_main();
    fprintf(stderr, "%s: the runner ended without reporting\n", argv[0]);
    return 2;
}
