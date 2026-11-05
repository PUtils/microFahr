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
 * Runs the compiler. So far it parses and checks a program, as code generation does not exist yet.
 *
 * Parameters
 *   argc - the argument count
 *   argv - --dump to print the syntax tree or --check to type check, then the source file
 *
 * Return value
 *   0 on success, 1 for a compile error, 2 for wrong arguments.
 */
int main(int argc, char **argv)
{
    const char *path;
    char *src;
    TokenList tokens;
    Node *tree;
    if (argc != 3 || (strcmp(argv[1], "--dump") != 0 && strcmp(argv[1], "--check") != 0)) {
        fprintf(stderr, "usage: mfc --dump file.fahr\n       mfc --check file.fahr\n");
        return 2;
    }
    path = argv[2];
    src = read_file(path);
    lex_source(path, src, &tokens);
    tree = parse_program(path, &tokens);
    if (strcmp(argv[1], "--check") == 0) {
        check_program(path, tree);
        return 0;
    }
    dump_node(tree);
    printf("\n");
    return 0;
}
