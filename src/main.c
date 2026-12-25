/* The MicroFahr compiler's entry point. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include "ast.h"
#include "nf_file.h"
#include "mfrun.h"
#include "nfrun_wasm.h"

extern const unsigned long mf_runner_len;
extern const unsigned char mf_runner[];
extern const unsigned long mf_window_runner_len;
extern const unsigned char mf_window_runner[];
extern const unsigned long mf_web_runner_len;
extern const unsigned char mf_web_runner[];
extern const unsigned long mf_web_page_len;
extern const unsigned char mf_web_page[];
extern const unsigned long mf_proved_runner_len;
extern const unsigned char mf_proved_runner[];
extern const unsigned long mf_proved_page_len;
extern const unsigned char mf_proved_page[];
extern const unsigned long mf_coi_len;
extern const unsigned char mf_coi[];
int nfas_main(int argc, char **argv);

#define MAX_FILES 256
#define WEB_NAME_MAX 200

/* How a web page runs its program: --web c, worker or jspi. */
enum { WEB_C, WEB_WORKER, WEB_JSPI };
static const char *const web_modes[] = { "c", "worker", "jspi" };

/* read_file
 *
 *   static char *read_file(const char *path);
 *
 * Reads a whole source file into memory.
 *
 * Parameters
 *   path - the file's path
 *
 * Return value
 *   Its contents, terminated by a zero byte.
 *
 * Errors
 *   Exits with status 1 if it cannot be read, or holds a zero byte, which could not be told from the end.
 */
static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    size_t room = 65536;
    size_t len = 0;
    char *buf;
    if (f == NULL) {
        fprintf(stderr, "%s: cannot open: %s\n", path, strerror(errno));
        exit(1);
    }
    buf = malloc(room);
    for (;;) {
        size_t got;
        if (buf == NULL) {
            fprintf(stderr, "out of memory\n");
            exit(1);
        }
        got = fread(buf + len, 1, room - len - 1, f);
        len = len + got;
        if (got == 0) {
            break;
        }
        if (len + 1 == room) {
            room = room * 2;
            buf = realloc(buf, room);
        }
    }
    fclose(f);
    buf[len] = 0;
    if (strlen(buf) != len) {
        fprintf(stderr, "%s: holds a zero byte\n", path);
        exit(1);
    }
    return buf;
}

/* asks_only
 *
 *   static int asks_only(const uint8_t *code, const nf_image *img, const uint8_t *allow);
 *
 * Whether every capability the bytecode requests is one allow names, to pick a runner. The runner's loader, nanoFahr's nfrun.pnk, makes the
 * same check again and is the one that counts.
 *
 * Parameters
 *   code  - the bytecode, already accepted by nf_parse
 *   img   - what nf_parse found in it
 *   allow - 16 bytes, nonzero for each capability offered
 *
 * Return value
 *   1 if they all are, else 0.
 */
static int asks_only(const uint8_t *code, const nf_image *img, const uint8_t *allow)
{
    uint64_t i;
    for (i = 0; i < img->cap_count; i = i + 1) {
        const uint8_t *p = code + 56 + 4 * i;
        uint32_t cap = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
        if (cap >= 16 || allow[cap] == 0) {
            return 0;
        }
    }
    return 1;
}

/* put_uleb
 *
 *   static void put_uleb(FILE *out, uint64_t v);
 *
 * Writes a number as WebAssembly writes one: unsigned LEB128, seven bits a byte, low first.
 *
 * Parameters
 *   out - where
 *   v   - the number
 *
 * Return value
 *   None.
 */
static void put_uleb(FILE *out, uint64_t v)
{
    for (;;) {
        int b = (int)(v & 127);
        v = v >> 7;
        if (v == 0) {
            fputc(b, out);
            return;
        }
        fputc(b | 128, out);
    }
}

/* uleb_len
 *
 *   static uint64_t uleb_len(uint64_t v);
 *
 * How many bytes put_uleb writes for a number.
 *
 * Parameters
 *   v - the number
 *
 * Return value
 *   From 1 to 10.
 */
static uint64_t uleb_len(uint64_t v)
{
    uint64_t n = 1;
    while (v >= 128) {
        v = v >> 7;
        n = n + 1;
    }
    return n;
}

/* web_name
 *
 *   static void web_name(const char *path, char *name);
 *
 * The name a web page and its module get: the source file's, without its directory or extension. It is used in a file name, a URL
 * and the page's text, so it is kept to letters, digits, '-' and '_', or is "program".
 *
 * Parameters
 *   path - the first source file
 *   name - receives the name, WEB_NAME_MAX bytes of room
 *
 * Return value
 *   None.
 */
static void web_name(const char *path, char *name)
{
    const char *base = strrchr(path, '/');
    size_t n = 0;
    base = base == NULL ? path : base + 1;
    while (base[n] != 0 && base[n] != '.' && n + 1 < WEB_NAME_MAX) {
        char c = base[n];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) {
            n = 0;
            break;
        }
        name[n] = c;
        n = n + 1;
    }
    if (n == 0) {
        strcpy(name, "program");
        return;
    }
    name[n] = 0;
}

/* write_page
 *
 *   static int write_page(const char *path, const unsigned char *page, unsigned long page_len, const char *name, const char *mode);
 *
 * Writes a page with the program's name for @NAME@ and the mode for @MODE@.
 *
 * Parameters
 *   path           - where
 *   page, page_len - the page
 *   name           - the program's name, from web_name
 *   mode           - the mode's name, from web_modes
 *
 * Return value
 *   0 on success, 1 on failure, after saying why.
 */
static int write_page(const char *path, const unsigned char *page, unsigned long page_len, const char *name, const char *mode)
{
    unsigned long i;
    FILE *out = fopen(path, "wb");
    if (out == NULL) {
        fprintf(stderr, "%s: cannot write\n", path);
        return 1;
    }
    for (i = 0; i < page_len; i = i + 1) {
        if (i + 6 <= page_len && memcmp(page + i, "@NAME@", 6) == 0) {
            fputs(name, out);
            i = i + 5;
        } else if (i + 6 <= page_len && memcmp(page + i, "@MODE@", 6) == 0) {
            fputs(mode, out);
            i = i + 5;
        } else {
            fputc(page[i], out);
        }
    }
    if (fclose(out) != 0) {
        fprintf(stderr, "%s: cannot write\n", path);
        return 1;
    }
    return 0;
}

/* dbg_code_len
 *
 *   static int64_t dbg_code_len(const char *dbg_path);
 *
 * Reads the `target code_len <n>` the sidecar declares, so the caller can check it against the
 * assembled bytecode.
 *
 * Parameters
 *   dbg_path - the .nfdbg sidecar
 *
 * Return value
 *   The declared instruction count, or -1 if the sidecar cannot be read or has no such line.
 */
static int64_t dbg_code_len(const char *dbg_path)
{
    FILE *f = fopen(dbg_path, "rb");
    char line[256];
    int64_t n = -1;
    if (f == NULL) {
        return -1;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        long long v;
        if (sscanf(line, " target code_len %lld", &v) == 1) {
            n = (int64_t)v;
            break;
        }
    }
    fclose(f);
    return n;
}

/* get64
 *
 *   static uint64_t get64(const uint8_t *p);
 *
 * The little-endian word at p.
 *
 * Parameters
 *   p - its first byte
 *
 * Return value
 *   The word.
 */
static uint64_t get64(const uint8_t *p)
{
    uint64_t v = 0;
    int i;
    for (i = 7; i >= 0; i = i - 1) {
        v = (v << 8) | p[i];
    }
    return v;
}

/* up8
 *
 *   static uint64_t up8(uint64_t v);
 *
 * v rounded up to a multiple of 8.
 *
 * Parameters
 *   v - the number, below 2 ** 63
 *
 * Return value
 *   The multiple.
 */
static uint64_t up8(uint64_t v)
{
    return (v + 7) / 8 * 8;
}

/* web_pages
 *
 *   static uint64_t web_pages(const uint8_t *code, size_t len);
 *
 * The memory the proved runner needs for this bytecode, in pages of 64 KiB, as nfrun.pnk lays it out: 320 bytes, the allow table of 16, the
 * file, the capability table, the two host buffers, the program's memory and the fast interpreter's table, 16 bytes an instruction.
 *
 * Parameters
 *   code, len - the bytecode, which the loader accepts
 *
 * Return value
 *   The number of pages.
 */
static uint64_t web_pages(const uint8_t *code, size_t len)
{
    uint64_t n = get64(code + 8);
    uint64_t mem = get64(code + 16);
    uint64_t io = get64(code + 24);
    uint64_t caps = get64(code + 32);
    uint64_t need = 320 + 16 + up8((uint64_t)len) + 8 * caps + up8(io + 31) + up8(io + 23) + up8(mem) + 16 * n;
    return (need + 65535) / 65536;
}

/* put_leb_fixed
 *
 *   static void put_leb_fixed(uint8_t *at, uint64_t v, int width);
 *
 * v in width bytes of LEB128, the last without its top bit: unsigned, or signed if v's top bit in the last byte is 0, as it is for every
 * size the proved runner takes.
 *
 * Parameters
 *   at    - where
 *   v     - the number
 *   width - how many bytes
 *
 * Return value
 *   None.
 */
static void put_leb_fixed(uint8_t *at, uint64_t v, int width)
{
    int i;
    for (i = 0; i < width; i = i + 1) {
        at[i] = (uint8_t)((v & 127) | (i + 1 < width ? 128 : 0));
        v = v >> 7;
    }
}

/* write_web
 *
 *   static int write_web(const char *dir, const char *name, const uint8_t *code, size_t len, int mode);
 *
 * Writes a program for a web page: DIR/index.html, the page with its host, and DIR/NAME.wasm, a runner with the bytecode added as a
 * custom section named "nanofahr.nfb", which a WebAssembly engine keeps and does not run. For worker and jspi the runner is nanoFahr's
 * proved one, hol/wasm/runner/nfrun.wasm, with its memory set to what the program needs where nfrun_wasm.h says; for worker,
 * DIR/coi.js too, the service worker that makes the page cross-origin isolated where its server does not. For c it is nanoFahr's
 * web/nfweb.c around the tested C VM.
 *
 * Parameters
 *   dir  - the directory, which exists
 *   name - the program's name, from web_name
 *   code - the bytecode
 *   len  - its length
 *   mode - WEB_C, WEB_WORKER or WEB_JSPI
 *
 * Return value
 *   0 on success, 1 on failure, after saying why.
 */
static int write_web(const char *dir, const char *name, const uint8_t *code, size_t len, int mode)
{
    static char path[4400];
    static uint8_t runner[65536];
    static const char section[] = "nanofahr.nfb";
    uint64_t name_len = sizeof section - 1;
    const uint8_t *module = mf_web_runner;
    unsigned long module_len = mf_web_runner_len;
    FILE *out;
    if (mode != WEB_C) {
        uint64_t pages = web_pages(code, len);
        if (pages > 65535 || mf_proved_runner_len > sizeof runner) {
            fprintf(stderr, "%s: the program needs more memory than a web page's, 4 GiB\n", dir);
            return 1;
        }
        memcpy(runner, mf_proved_runner, mf_proved_runner_len);
        put_leb_fixed(runner + NFRUN_WASM_PAGES_AT, pages, 3);
        put_leb_fixed(runner + NFRUN_WASM_MOST_PAGES_AT, pages, 3);
        put_leb_fixed(runner + NFRUN_WASM_TOP_AT, 65536 * pages, 5);
        module = runner;
        module_len = mf_proved_runner_len;
    }
    snprintf(path, sizeof path, "%s/%s.wasm", dir, name);
    out = fopen(path, "wb");
    if (out == NULL) {
        fprintf(stderr, "%s: cannot write\n", path);
        return 1;
    }
    fwrite(module, 1, module_len, out);
    fputc(0, out);
    put_uleb(out, uleb_len(name_len) + name_len + (uint64_t)len);
    put_uleb(out, name_len);
    fwrite(section, 1, (size_t)name_len, out);
    fwrite(code, 1, len, out);
    if (fclose(out) != 0) {
        fprintf(stderr, "%s: cannot write\n", path);
        return 1;
    }
    if (mode == WEB_WORKER) {
        snprintf(path, sizeof path, "%s/coi.js", dir);
        out = fopen(path, "wb");
        if (out == NULL || fwrite(mf_coi, 1, mf_coi_len, out) != mf_coi_len || fclose(out) != 0) {
            fprintf(stderr, "%s: cannot write\n", path);
            return 1;
        }
    }
    snprintf(path, sizeof path, "%s/index.html", dir);
    if (mode == WEB_C) {
        return write_page(path, mf_web_page, mf_web_page_len, name, web_modes[mode]);
    }
    return write_page(path, mf_proved_page, mf_proved_page_len, name, web_modes[mode]);
}

/* build_program
 *
 *   static int build_program(const char *asm_path, const char *out_path, int bytecode_only, const char *web, int web_mode, const char *dbg_path);
 *
 * Takes assembly the rest of the way: assembles it, picks the runner that offers what it asks for, and writes the result, which is that runner with the bytecode
 * added. A program that does not ask for a window does not get the runner that links a graphics library. For a web page, the one web runner offers all five.
 *
 * Parameters
 *   asm_path      - the assembly
 *   out_path      - what to write
 *   bytecode_only - 1 to write the bytecode alone, for another host
 *   web           - NULL, or the program's name, to write a web page into the directory out_path, with write_web
 *   web_mode      - for a web page, how it runs: WEB_C, WEB_WORKER or WEB_JSPI
 *   dbg_path      - NULL, or the .nfdbg sidecar generate_program wrote, whose instruction count is checked against the assembled bytecode
 *
 * Return value
 *   0 on success, 1 on failure, after saying why.
 */
static int build_program(const char *asm_path, const char *out_path, int bytecode_only, const char *web, int web_mode, const char *dbg_path)
{
    static char nfb_path[4200];
    uint8_t allow[16];
    nf_limits lim;
    nf_image img;
    char *as_args[4];
    FILE *in;
    FILE *out;
    uint8_t *code;
    size_t room = 1 << 20;
    size_t len = 0;
    int i;
    int window = 0;
    snprintf(nfb_path, sizeof nfb_path, "%s.nfb", asm_path);
    as_args[0] = "nfas";
    as_args[1] = (char *)asm_path;
    as_args[2] = "-o";
    as_args[3] = nfb_path;
    if (nfas_main(4, as_args) != 0) {
        return 1;
    }
    in = fopen(nfb_path, "rb");
    code = malloc(room);
    if (in == NULL || code == NULL) {
        fprintf(stderr, "%s: cannot read\n", nfb_path);
        return 1;
    }
    for (;;) {
        size_t got = fread(code + len, 1, room - len, in);
        len = len + got;
        if (got == 0) {
            break;
        }
        if (len == room) {
            room = room * 2;
            code = realloc(code, room);
            if (code == NULL) {
                fprintf(stderr, "out of memory\n");
                exit(1);
            }
        }
    }
    fclose(in);
    remove(nfb_path);
    if (dbg_path != NULL) {
        /* The sidecar's line table is keyed to instruction indices mfc counted as it generated.
           Check that count against the bytecode the assembler actually produced, so a counting
           bug cannot ship a sidecar that points the debugger at the wrong instructions. */
        nf_limits dlim;
        nf_image dimg;
        int64_t declared = dbg_code_len(dbg_path);
        dlim.max_code = 0xffffffffffffffffULL;
        dlim.max_mem = 0xffffffffffffffffULL;
        dlim.max_io = 0xffffffffffffffffULL;
        dlim.max_caps = 0xffffffffffffffffULL;
        dlim.allow_modules = 0xffffffffffffffffULL;
        if (nf_parse(code, (uint64_t)len, &dlim, &dimg) != NF_FILE_OK || declared != (int64_t)dimg.code_len) {
            remove(dbg_path);
            fprintf(stderr, "%s: the debug sidecar's instruction count does not match the bytecode, which is a bug in this compiler\n", dbg_path);
            return 1;
        }
    }
    out = NULL;
    if (web == NULL) {
        out = fopen(out_path, "wb");
        if (out == NULL) {
            fprintf(stderr, "%s: cannot write\n", out_path);
            return 1;
        }
    }
    if (bytecode_only) {
        fwrite(code, 1, len, out);
        fclose(out);
        return 0;
    }
    lim.max_code = 0xffffffffffffffffULL;
    lim.max_mem = 1ULL << 32;
    lim.max_io = 1ULL << 32;
    lim.max_caps = 16;
    lim.allow_modules = 0xffffffffffffffffULL;
    memset(allow, 0, sizeof allow);
    allow[1] = 1;
    allow[2] = 1;
    allow[6] = 1;
    allow[7] = 1;
    allow[8] = 1;
    allow[9] = 1;
    if (nf_parse(code, (uint64_t)len, &lim, &img) != NF_FILE_OK) {
        if (out != NULL) {
            fclose(out);
            remove(out_path);
        }
        fprintf(stderr, "%s: the assembler produced a file the loader refuses, which is a bug in this compiler\n", out_path);
        return 1;
    }
    if (!asks_only(code, &img, allow)) {
        allow[3] = 1;
        allow[4] = 1;
        allow[5] = 1;
        window = 1;
        if (!asks_only(code, &img, allow)) {
            if (out != NULL) {
                fclose(out);
                remove(out_path);
            }
            fprintf(stderr, "%s: this program asks for a capability the built-in hosts do not offer. They offer 1, print, 2, reading stdin, 6, entropy, 7, the monotonic clock, 8, the wall clock, 9, the command-line arguments, 3, window_open, 4, window_show, and 5, poll_event. Use --nfb to build for another host.\n", out_path);
            return 1;
        }
    }
    if (web != NULL) {
        return write_web(out_path, web, code, len, web_mode);
    }
    if (window) {
        fwrite(mf_window_runner, 1, mf_window_runner_len, out);
    } else {
        fwrite(mf_runner, 1, mf_runner_len, out);
    }
    fwrite(code, 1, len, out);
    for (i = 0; i < 8; i = i + 1) {
        fputc((int)(((uint64_t)len >> (8 * i)) & 255), out);
    }
    fwrite(MF_MAGIC, 1, 8, out);
    fclose(out);
    if (chmod(out_path, 0755) != 0) {
        fprintf(stderr, "%s: cannot make it executable\n", out_path);
        return 1;
    }
    return 0;
}

/* main
 *
 *   int main(int argc, char **argv);
 *
 * Runs the compiler. Every file is named together, sharing one namespace and one set of labels in the order given. There is no linker.
 *
 * Parameters
 *   argc - the argument count
 *   argv - source files, and: -o FILE to name the output, a.out by default, -S to stop at assembly, --nfb to stop at bytecode, --dump to print the
 *          syntax tree, --check to only check, --heap BYTES, --proofs FILE to check one source file and write its proofs to FILE for the prover,
 *          --target web to write a web page instead, into the directory -o names, web by default, and --web c, worker or jspi for how
 *          it runs: the proved runner in a worker, the default, or through JavaScript Promise Integration, or the tested C VM
 *
 * Return value
 *   0 on success, 1 for a compile error, 2 for wrong arguments.
 *
 * Example
 *   mfc main.mfahr ui.mfahr -o game
 *   mfc life.mfahr --target web -o out
 *   mfc fire.mfahr --target web --web jspi
 */
int main(int argc, char **argv)
{
    /* Static because CompCert 3.18 on arm64 macOS can misalign the stack pointer while making a frame of over 2 KiB, which stops the program with a bus error. */
    static const char *paths[MAX_FILES];
    static char asm_path[4096];
    static char *sources[MAX_FILES];
    static char *items[MAX_FILES];
    static char name[WEB_NAME_MAX];
    int path_count = 0;
    const char *proofs_path = NULL;
    const char *out_path = NULL;
    const char *mode = NULL;
    TokenList tokens;
    Node *tree;
    int64_t heap = 1048576;
    int i;
    int usage = 0;
    int to_asm = 0;
    int to_nfb = 0;
    int to_web = 0;
    int to_dbg = 0;
    static char dbg_path[4200];
    const char *sidecar = NULL;
    int web_mode = WEB_WORKER;
    int web_given = 0;
    int r;
    FILE *out;
    tokens.items = NULL;
    tokens.count = 0;
    for (i = 1; i < argc; i = i + 1) {
        if (strcmp(argv[i], "--dump") == 0 || strcmp(argv[i], "--check") == 0) {
            mode = argv[i];
        } else if (strcmp(argv[i], "-S") == 0) {
            to_asm = 1;
        } else if (strcmp(argv[i], "--nfb") == 0) {
            to_nfb = 1;
        } else if (strcmp(argv[i], "-g") == 0) {
            to_dbg = 1;
        } else if (strcmp(argv[i], "--target") == 0 && i + 1 < argc) {
            i = i + 1;
            if (strcmp(argv[i], "web") == 0) {
                to_web = 1;
            } else if (strcmp(argv[i], "native") == 0) {
                to_web = 0;
            } else {
                usage = 1;
            }
        } else if (strcmp(argv[i], "--web") == 0 && i + 1 < argc) {
            int m;
            i = i + 1;
            web_given = 1;
            web_mode = -1;
            for (m = WEB_C; m <= WEB_JSPI; m = m + 1) {
                if (strcmp(argv[i], web_modes[m]) == 0) {
                    web_mode = m;
                }
            }
            if (web_mode < 0) {
                usage = 1;
            }
        } else if (strcmp(argv[i], "--proofs") == 0 && i + 1 < argc) {
            i = i + 1;
            proofs_path = argv[i];
        } else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            i = i + 1;
            out_path = argv[i];
        } else if (strcmp(argv[i], "--heap") == 0 && i + 1 < argc) {
            int64_t value = strtoll(argv[i + 1], NULL, 10);
            if (value <= 0 || value > 1073741824LL) {
                fprintf(stderr, "%s: from 1 byte to 1 GiB\n", argv[i]);
                return 2;
            }
            heap = value;
            i = i + 1;
        } else if (argv[i][0] != '-' && path_count < MAX_FILES) {
            paths[path_count] = argv[i];
            path_count = path_count + 1;
        } else {
            usage = 1;
        }
    }
    if (proofs_path != NULL && (mode != NULL || out_path != NULL || to_asm || to_nfb || path_count != 1)) {
        usage = 1;
    }
    if ((to_web && (proofs_path != NULL || mode != NULL || to_asm || to_nfb)) || (web_given && !to_web)) {
        usage = 1;
    }
    /* -g writes a .nfdbg sidecar next to the bytecode, so it only goes with a bytecode build. */
    if (to_dbg && (mode != NULL || proofs_path != NULL || to_asm || to_web)) {
        usage = 1;
    }
    if (usage || path_count == 0 || (mode != NULL && (out_path != NULL || to_asm || to_nfb)) || (to_asm && to_nfb)) {
        fprintf(stderr, "usage: mfc files.mfahr [-o FILE] [-S | --nfb] [-g] [--heap BYTES]\n       mfc files.mfahr --target web [--web worker|jspi|c] [-o DIR] [--heap BYTES]\n       mfc --check files.mfahr\n       mfc --dump files.mfahr\n       mfc --proofs FILE.fp file.mfahr\n");
        return 2;
    }
    if (proofs_path != NULL && strcmp(proofs_path, paths[0]) == 0) {
        fprintf(stderr, "%s: this is the source file, and would be overwritten by the proofs\n", proofs_path);
        return 2;
    }
    if (out_path == NULL) {
        out_path = to_web ? "web" : to_asm ? "a.nfahr" : to_nfb ? "a.nfb" : "a.out";
    }
    for (i = 0; i < path_count; i = i + 1) {
        if (mode == NULL && strcmp(paths[i], out_path) == 0) {
            fprintf(stderr, "%s: this is a source file, and would be overwritten by the output\n", out_path);
            return 2;
        }
        /* Proof items are taken out first, and their lines left empty, so they change nothing about the program. */
        sources[i] = read_file(paths[i]);
        items[i] = proofs_take(paths[i], sources[i]);
        lex_source(paths[i], sources[i], &tokens);
    }
    tree = parse_program(&tokens);
    proofs_clauses(tree);
    if (mode != NULL && strcmp(mode, "--dump") == 0) {
        dump_node(tree);
        printf("\n");
        return 0;
    }
    check_program(tree);
    if (proofs_path != NULL) {
        out = fopen(proofs_path, "wb");
        if (out == NULL) {
            fprintf(stderr, "%s: cannot write\n", proofs_path);
            return 1;
        }
        proofs_write(paths[0], items[0], sources[0], tree, out);
        fclose(out);
        return 0;
    }
    if (mode != NULL) {
        return 0;
    }
    if (to_web) {
        /* The directory may be there already: what is written replaces index.html, NAME.wasm and coi.js in it, and nothing else. */
        web_name(paths[0], name);
        if (mkdir(out_path, 0755) != 0 && errno != EEXIST) {
            fprintf(stderr, "%s: cannot make the directory: %s\n", out_path, strerror(errno));
            return 1;
        }
        snprintf(asm_path, sizeof asm_path, "%s/%s.nfahr", out_path, name);
    } else if (to_asm) {
        snprintf(asm_path, sizeof asm_path, "%s", out_path);
    } else {
        snprintf(asm_path, sizeof asm_path, "%s.nfahr", out_path);
    }
    out = fopen(asm_path, "wb");
    if (out == NULL) {
        fprintf(stderr, "%s: cannot write\n", asm_path);
        return 1;
    }
    if (to_dbg) {
        snprintf(dbg_path, sizeof dbg_path, "%s.nfdbg", out_path);
        sidecar = dbg_path;
    }
    generate_program(paths[0], tree, out, heap, sidecar);
    fclose(out);
    if (to_asm) {
        return 0;
    }
    r = build_program(asm_path, out_path, to_nfb, to_web ? name : NULL, web_mode, sidecar);
    remove(asm_path);
    return r;
}
