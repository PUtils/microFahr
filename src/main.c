/* The MicroFahr compiler's entry point. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include "ast.h"
#include "nf_file.h"
#include "mfrun.h"

extern const unsigned long mf_runner_len;
extern const unsigned char mf_runner[];
extern const unsigned long mf_window_runner_len;
extern const unsigned char mf_window_runner[];
int nfas_main(int argc, char **argv);

#define MAX_FILES 256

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

/* build_program
 *
 *   static int build_program(const char *asm_path, const char *out_path, int bytecode_only);
 *
 * Takes assembly the rest of the way: assembles it, picks the runner that offers what it asks for, and writes the result, which is that runner with the bytecode
 * added. A program that does not ask for a window does not get the runner that links a graphics library.
 *
 * Parameters
 *   asm_path      - the assembly
 *   out_path      - what to write
 *   bytecode_only - 1 to write the bytecode alone, for another host
 *
 * Return value
 *   0 on success, 1 on failure, after saying why.
 */
static int build_program(const char *asm_path, const char *out_path, int bytecode_only)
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
    out = fopen(out_path, "wb");
    if (out == NULL) {
        fprintf(stderr, "%s: cannot write\n", out_path);
        return 1;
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
    if (nf_parse(code, (uint64_t)len, &lim, &img) != NF_FILE_OK) {
        fclose(out);
        remove(out_path);
        fprintf(stderr, "%s: the assembler produced a file the loader refuses, which is a bug in this compiler\n", out_path);
        return 1;
    }
    if (!asks_only(code, &img, allow)) {
        allow[3] = 1;
        allow[4] = 1;
        allow[5] = 1;
        window = 1;
        if (!asks_only(code, &img, allow)) {
            fclose(out);
            remove(out_path);
            fprintf(stderr, "%s: this program asks for a capability the built-in hosts do not offer. They offer 1, print, 2, reading stdin, 3, window_open, 4, window_show, and 5, poll_event. Use --nfb to build for another host.\n", out_path);
            return 1;
        }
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
 *          syntax tree, --check to only check, --heap BYTES, --proofs FILE to check one source file and write its proofs to FILE for the prover
 *
 * Return value
 *   0 on success, 1 for a compile error, 2 for wrong arguments.
 *
 * Example
 *   mfc main.mfahr ui.mfahr -o game
 */
int main(int argc, char **argv)
{
    /* Static because CompCert 3.18 on arm64 macOS can misalign the stack pointer while making a frame of over 2 KiB, which stops the program with a bus error. */
    static const char *paths[MAX_FILES];
    static char asm_path[4096];
    static char *sources[MAX_FILES];
    static char *items[MAX_FILES];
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
    if (usage || path_count == 0 || (mode != NULL && (out_path != NULL || to_asm || to_nfb)) || (to_asm && to_nfb)) {
        fprintf(stderr, "usage: mfc files.mfahr [-o FILE] [-S | --nfb] [--heap BYTES]\n       mfc --check files.mfahr\n       mfc --dump files.mfahr\n       mfc --proofs FILE.fp file.mfahr\n");
        return 2;
    }
    if (proofs_path != NULL && strcmp(proofs_path, paths[0]) == 0) {
        fprintf(stderr, "%s: this is the source file, and would be overwritten by the proofs\n", proofs_path);
        return 2;
    }
    if (out_path == NULL) {
        out_path = to_asm ? "a.nfahr" : to_nfb ? "a.nfb" : "a.out";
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
    if (to_asm) {
        snprintf(asm_path, sizeof asm_path, "%s", out_path);
    } else {
        snprintf(asm_path, sizeof asm_path, "%s.nfahr", out_path);
    }
    out = fopen(asm_path, "wb");
    if (out == NULL) {
        fprintf(stderr, "%s: cannot write\n", asm_path);
        return 1;
    }
    generate_program(paths[0], tree, out, heap);
    fclose(out);
    if (to_asm) {
        return 0;
    }
    r = build_program(asm_path, out_path, to_nfb);
    remove(asm_path);
    return r;
}
