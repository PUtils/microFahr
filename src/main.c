/* The MicroFahr compiler's entry point. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ast.h"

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
        fprintf(stderr, "%s: cannot open\n", path);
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

/* main
 *
 *   int main(int argc, char **argv);
 *
 * Runs the compiler.
 *
 * Parameters
 *   argc - the argument count
 *   argv - --dump file to print the syntax tree, --check file to type check, or file [--stack BYTES] -o out.nfahr to compile
 *
 * Return value
 *   0 on success, 1 for a compile error, 2 for wrong arguments.
 *
 * Example
 *   mfc examples/life.fahr -o life.nfahr
 */
int main(int argc, char **argv)
{
    const char *path = NULL;
    const char *out_path = NULL;
    const char *mode = NULL;
    char *src;
    TokenList tokens;
    Node *tree;
    int64_t stack = 262144;
    int i;
    FILE *out;
    for (i = 1; i < argc; i = i + 1) {
        if (strcmp(argv[i], "--dump") == 0 || strcmp(argv[i], "--check") == 0) {
            mode = argv[i];
        } else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            i = i + 1;
            out_path = argv[i];
        } else if (strcmp(argv[i], "--stack") == 0 && i + 1 < argc) {
            i = i + 1;
            stack = strtoll(argv[i], NULL, 10);
            if (stack <= 0 || stack > 1073741824LL) {
                fprintf(stderr, "--stack: from 1 byte to 1 GiB\n");
                return 2;
            }
        } else if (path == NULL && argv[i][0] != '-') {
            path = argv[i];
        } else {
            path = NULL;
            break;
        }
    }
    if (path == NULL || (mode == NULL && out_path == NULL) || (mode != NULL && out_path != NULL)) {
        fprintf(stderr, "usage: mfc --dump file.fahr\n       mfc --check file.fahr\n       mfc file.fahr [--stack BYTES] -o out.nfahr\n");
        return 2;
    }
    src = read_file(path);
    lex_source(path, src, &tokens);
    tree = parse_program(path, &tokens);
    if (mode != NULL && strcmp(mode, "--dump") == 0) {
        dump_node(tree);
        printf("\n");
        return 0;
    }
    check_program(path, tree);
    if (mode != NULL) {
        return 0;
    }
    out = fopen(out_path, "wb");
    if (out == NULL) {
        fprintf(stderr, "%s: cannot write\n", out_path);
        return 1;
    }
    generate_program(path, tree, out, stack);
    fclose(out);
    return 0;
}
