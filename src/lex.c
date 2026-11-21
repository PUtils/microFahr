/* The lexer: source text in, a list of tokens out. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lex.h"

#define MAX_LABELS 1024

/* @NAME value: every later NAME is replaced by the tokens of value. */
typedef struct {
    const char *name;
    Token *tokens;
    int count;
} Label;

typedef struct {
    const char *file;
    const char *p;
    int line;
    int col;
    TokenList out;
    int room;
    Label labels[MAX_LABELS];
    int label_count;
} Lexer;

typedef struct {
    const char *word;
    TokenKind kind;
} Keyword;

static const Keyword KEYWORDS[] = {
    {"const", T_CONST}, {"host", T_HOST}, {"global", T_GLOBAL}, {"struct", T_STRUCT}, {"ngc", T_NGC},
    {"gc", T_GC}, {"read", T_READ}, {"edit", T_EDIT}, {"if", T_IF}, {"else", T_ELSE},
    {"while", T_WHILE}, {"for", T_FOR}, {"in", T_IN}, {"ret", T_RETURN},
    {"break", T_BREAK}, {"continue", T_CONTINUE}, {"skip", T_SKIP}, {"as", T_AS}, {"is", T_IS},
    {"and", T_AND}, {"or", T_OR}, {"not", T_NOT}, {"true", T_TRUE}, {"false", T_FALSE},
    {"Undefined", T_UNDEFINED}, {"alloc", T_ALLOC}, {"ptr", T_PTR}, {"adr", T_ADR}, {"modulo", T_MODULO}, {"i8", T_TYPE}, {"i16", T_TYPE}, {"i32", T_TYPE}, {"i64", T_TYPE},
    {"u8", T_TYPE}, {"u16", T_TYPE}, {"u32", T_TYPE}, {"u64", T_TYPE}, {"f64", T_TYPE},
    {"bool", T_TYPE}, {"void", T_TYPE},
};

/* Types whose width depends on the platform in C, refused with a message saying why. */
static const char *const VAGUE_TYPES[] = {"int", "long", "short", "char", "unsigned", "signed", "float", "double"};

/* Where each error is explained, and a fix for those whose message does not carry one. Matched on how the message starts. A test checks that
   every page exists and that every entry still matches a message the compiler can give. */
typedef struct {
    const char *starts;
    const char *page;
    const char *fix;
} Hint;

static const Hint HINTS[] = {
    {"this index is not proved", "proof", NULL},
    {"this could wrap past the ends of", "modulo", NULL},
    {"this is not proved to be inside", "range", NULL},
    {"this could step outside", "range", NULL},
    {"an array's elements start at 0", "range", NULL},
    {"a struct's fields start at 0", "range", NULL},
    {"a global with no initial value starts at 0", "range", NULL},
    {"alloc gives cleared memory", "range", NULL},
    {"a range type's ends", "range", NULL},
    {"this range", "range", NULL},
    {"only an integer type can have a range", "range", NULL},
    {"a modulo type wraps, so it cannot also have a range", "range", NULL},
    {"a host's", "range", NULL},
    {"only an unsigned type can be modulo", "modulo", NULL},
    {"this could be Undefined", "undefined", NULL},
    {"this can never be Undefined", "undefined", NULL},
    {"this type cannot hold Undefined", "undefined", NULL},
    {"an else block has to leave", "undefined", NULL},
    {"skip gives Undefined", "skip", "use else instead, or make the function return a signed type or a pointer"},
    {"there is no ? here", "skip", NULL},
    {"this divisor is not proved", "divide", NULL},
    {"this divides by zero", "divide", NULL},
    {"this is used before it has a value", "initial-values", NULL},
    {"there are no implicit conversions", "as", "convert it with as, like value as i64"},
    {"as only converts between numbers", "as", NULL},
    {"this is written ret", "ret", "write ret value; or ret;"},
    {"this function has to return", "ret", "give ret a value"},
    {"this function returns nothing", "ret", "leave the value out: ret;"},
    {"this function can reach its end", "ret", NULL},
    {"a pointer's type is written", "ptr", NULL},
    {"only a pointer can be followed", "ptr", NULL},
    {"only a global's", "ptr", "pass it with read or edit instead"},
    {"only something with a place in memory has an address", "ptr", NULL},
    {"free takes", "free", NULL},
    {"this borrows what a pointer points at", "free", NULL},
    {"working out this", "free", NULL},
    {"working this out", "free", NULL},
    {"alloc's count", "alloc", NULL},
    {"MicroFahr has labels for this", "labels", NULL},
    {"a label", "labels", NULL},
    {"this label", "labels", NULL},
    {"expected a label's name", "labels", NULL},
    {"nothing can follow a label's value", "labels", NULL},
    {"this name is taken by a label", "labels", "choose another name"},
    {"this name is already used above, so a label", "labels", "choose another name for the label"},
    {"too many labels", "labels", NULL},
    {"comparisons do not chain", "operators", NULL},
    {"MicroFahr has no bitwise operators", "bitwise", NULL},
    {"MicroFahr only has manual allocation", "gc-ngc", NULL},
    {"names use English letters", "names", NULL},
    {"this name does not exist", "names", NULL},
    {"this name is already taken", "names", "choose another name"},
    {"types state their width", "i64", NULL},
    {"a global's initial value", "global", "give it a number, true or false, or set it in main"},
    {"a project has one global block", "global", "move these into the first global block"},
    {"a program needs a main function", "main", NULL},
    {"main has to be", "main", "write it as i64 main()"},
    {"this is borrowed twice", "edit", NULL},
    {"this is read-only here, so it cannot be passed to edit", "read", NULL},
    {"this is read-only here", "read", "take it with edit instead of read"},
    {"a string can only be passed", "read", NULL},
    {"only something with a place in memory can be borrowed", "read", "put it in a variable first"},
    {"++ and --", "increment", NULL},
    {"a condition has to be bool", "if", "compare it, like x != 0"},
    {"and and or need bool", "and", NULL},
    {"not needs bool", "not", NULL},
    {"bool has only", "bool", NULL},
    {"this is not inside a loop", "break", NULL},
    {"a host function", "host", NULL},
    {"this capability is already used", "host", "give each host function its own number"},
    {"a struct cannot hold itself", "struct", NULL},
    {"this struct has no such field", "struct", NULL},
    {"this field already exists", "struct", NULL},
    {"this has no fields", "member", NULL},
    {"an array's length", "arrays", NULL},
    {"only a read or edit parameter or a pointer can leave", "arrays", NULL},
    {"an array with no fixed size", "arrays", NULL},
    {"only an array can be indexed", "index-operator", NULL},
    {"an index has to be an integer", "index-operator", NULL},
    {"a range test needs an integer", "in", NULL},
    {"too many arguments to", "call", NULL},
    {"too few arguments to", "call", NULL},
    {"this call can lead back to itself", "call", NULL},
    {"this function does not exist", "call", NULL},
    {"there is no % on floats", "remainder", NULL},
    {"only a signed number can be negated", "subtract", NULL},
    {"this number does not fit", "literals", NULL},
    {"this constant arithmetic does not fit", "literals", NULL},
    {"a number cannot", "literals", NULL},
    {"a character literal", "literals", NULL},
    {"this escape does not exist", "literals", NULL},
    {"this string does not end", "literals", NULL},
    {"this comment does not end", "comments", NULL},
    {"this cannot be compared", "equal", NULL},
    {"a variable cannot be void", "void", NULL},
    {"there are no arrays of void", "void", NULL},
    {"this arithmetic needs numbers", "operators", NULL},
};

#define MAX_SOURCES 256

/* Every file's text, kept so that an error can show the line it is on. */
static const char *source_names[MAX_SOURCES];
static const char *source_texts[MAX_SOURCES];
static int source_count;

/* show_line
 *
 *   static void show_line(const char *file, int line, int col);
 *
 * Prints the source line an error is on, and a caret under the column.
 *
 * Parameters
 *   file - the file
 *   line - the line, from 1
 *   col  - the column, from 1
 *
 * Return value
 *   None. Nothing is printed if the file's text is not known.
 */
static void show_line(const char *file, int line, int col)
{
    const char *p = NULL;
    const char *end;
    int i;
    int n;
    for (i = 0; i < source_count; i = i + 1) {
        if (strcmp(source_names[i], file) == 0) {
            p = source_texts[i];
        }
    }
    if (p == NULL) {
        return;
    }
    for (n = 1; n < line && *p != 0; p = p + 1) {
        if (*p == '\n') {
            n = n + 1;
        }
    }
    if (n != line) {
        return;
    }
    end = strchr(p, '\n');
    if (end == NULL) {
        end = p + strlen(p);
    }
    fprintf(stderr, " %4d | %.*s\n      | ", line, (int)(end - p), p);
    /* Tabs are kept, so the caret lines up however wide the terminal shows them. */
    for (i = 0; i < col - 1 && p + i < end; i = i + 1) {
        fputc(p[i] == '\t' ? '\t' : ' ', stderr);
    }
    fputs("^\n", stderr);
}

/* joins_directly
 *
 *   static int joins_directly(const char *what, size_t len);
 *
 * Decides whether the text an error is about follows its message as part of the sentence, as in "this is written ret, not 'return'", or after a colon.
 * A message ending in its own colon keeps it.
 *
 * Parameters
 *   what - the message
 *   len  - how much of it is the message, before any fix
 *
 * Return value
 *   1 if the message ends with a word that leads into the text, or with a colon of its own, otherwise 0.
 */
static int joins_directly(const char *what, size_t len)
{
    static const char *const WORDS[] = {" not", " be", " to", " by", " of", " at", " before", " no", " is", " returns", " in"};
    size_t i;
    if (len > 0 && what[len - 1] == ':') {
        return 1;
    }
    for (i = 0; i < sizeof WORDS / sizeof WORDS[0]; i = i + 1) {
        size_t w = strlen(WORDS[i]);
        if (len >= w && strncmp(what + len - w, WORDS[i], w) == 0) {
            return 1;
        }
    }
    return 0;
}

/* remember_source
 *
 *   void remember_source(const char *file, const char *text);
 *
 * Keeps a file's text, so that an error in it can show its line.
 *
 * Parameters
 *   file - the file's name
 *   text - its contents, which have to last as long as the compiler runs
 *
 * Return value
 *   None. Past MAX_SOURCES files, errors show no line.
 */
void remember_source(const char *file, const char *text)
{
    if (source_count < MAX_SOURCES) {
        source_names[source_count] = file;
        source_texts[source_count] = text;
        source_count = source_count + 1;
    }
}

/* mf_error
 *
 *   void mf_error(const char *file, int line, int col, const char *message, const char *detail);
 *
 * Reports a compile error and stops the compiler: where it is, what is wrong, the line with a caret under the place, how to fix it, and the page of the
 * reference that explains it. There is no recovery, so a program has at most one error reported per run.
 *
 * Parameters
 *   file    - the source file's name
 *   line    - the line, from 1
 *   col     - the column, from 1
 *   message - what is wrong, then, after a |, how to fix it, if the message knows
 *   detail  - the text it is about, shown in quotes, or NULL
 *
 * Return value
 *   Does not return. The process exits with status 1.
 *
 * Example
 *   mf_error("a.mfahr", 4, 11, "this divisor is not proved to be non-zero|test it first", NULL) prints
 *   a.mfahr:4:11: error: this divisor is not proved to be non-zero, then the line, a caret, the fix, and the page about division.
 */
void mf_error(const char *file, int line, int col, const char *message, const char *detail)
{
    const char *bar = strchr(message, '|');
    size_t len = bar != NULL ? (size_t)(bar - message) : strlen(message);
    const char *fix = bar != NULL ? bar + 1 : NULL;
    const char *page = NULL;
    size_t i;
    for (i = 0; i < sizeof HINTS / sizeof HINTS[0]; i = i + 1) {
        size_t n = strlen(HINTS[i].starts);
        if (strncmp(message, HINTS[i].starts, n) == 0) {
            page = HINTS[i].page;
            if (fix == NULL) {
                fix = HINTS[i].fix;
            }
            break;
        }
    }
    fprintf(stderr, "%s:%d:%d: error: ", file, line, col);
    if (detail != NULL) {
        fprintf(stderr, "%.*s%s'%s'\n", (int)len, message, joins_directly(message, len) ? " " : ": ", detail);
    } else {
        fprintf(stderr, "%.*s\n", (int)len, message);
    }
    show_line(file, line, col);
    if (fix != NULL) {
        fprintf(stderr, "   fix: %s\n", fix);
    }
    if (page != NULL) {
        fprintf(stderr, "   see: docs/reference/%s.md\n", page);
    }
    exit(1);
}

/* lex_fail
 *
 *   static void lex_fail(const Lexer *lx, const char *message, const char *detail);
 *
 * Reports a compile error at the lexer's current position.
 *
 * Parameters
 *   lx      - the lexer
 *   message - what is wrong
 *   detail  - the text it is about, or NULL
 *
 * Return value
 *   Does not return.
 */
static void lex_fail(const Lexer *lx, const char *message, const char *detail)
{
    mf_error(lx->file, lx->line, lx->col, message, detail);
}

/* advance
 *
 *   static void advance(Lexer *lx);
 *
 * Moves past one character, keeping the line and column up to date.
 *
 * Parameters
 *   lx - the lexer, which must not be at the end of the source
 *
 * Return value
 *   None.
 */
static void advance(Lexer *lx)
{
    if (*lx->p == '\n') {
        lx->line = lx->line + 1;
        lx->col = 1;
    } else {
        lx->col = lx->col + 1;
    }
    lx->p = lx->p + 1;
}

/* copy_range
 *
 *   static char *copy_range(const char *start, size_t len);
 *
 * Copies part of the source into its own string, which lasts as long as the compiler runs.
 *
 * Parameters
 *   start - the first character
 *   len   - how many characters
 *
 * Return value
 *   A new string, terminated by a zero byte.
 *
 * Errors
 *   Exits with status 1 if out of memory.
 */
static char *copy_range(const char *start, size_t len)
{
    char *s = malloc(len + 1);
    if (s == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    memcpy(s, start, len);
    s[len] = 0;
    return s;
}

/* push
 *
 *   static void push(Lexer *lx, const Token *t);
 *
 * Appends a token to the output, growing it as needed.
 *
 * Parameters
 *   lx - the lexer
 *   t  - the token, which is copied
 *
 * Return value
 *   None.
 *
 * Errors
 *   Exits with status 1 if out of memory.
 */
static void push(Lexer *lx, const Token *t)
{
    if (lx->out.count == lx->room) {
        lx->room = lx->room == 0 ? 256 : lx->room * 2;
        lx->out.items = realloc(lx->out.items, (size_t)lx->room * sizeof(Token));
        if (lx->out.items == NULL) {
            fprintf(stderr, "out of memory\n");
            exit(1);
        }
    }
    lx->out.items[lx->out.count] = *t;
    lx->out.items[lx->out.count].label = NULL;
    lx->out.items[lx->out.count].file = lx->file;
    lx->out.count = lx->out.count + 1;
}

/* skip_space
 *
 *   static void skip_space(Lexer *lx);
 *
 * Moves past whitespace and comments, both // to the end of the line and block comments.
 *
 * Parameters
 *   lx - the lexer
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error if a block comment does not end.
 */
static void skip_space(Lexer *lx)
{
    for (;;) {
        char c = *lx->p;
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            advance(lx);
        } else if (c == '/' && lx->p[1] == '/') {
            while (*lx->p != 0 && *lx->p != '\n') {
                advance(lx);
            }
        } else if (c == '/' && lx->p[1] == '*') {
            advance(lx);
            advance(lx);
            while (!(lx->p[0] == '*' && lx->p[1] == '/')) {
                if (*lx->p == 0) {
                    lex_fail(lx, "this comment does not end", NULL);
                }
                advance(lx);
            }
            advance(lx);
            advance(lx);
        } else {
            return;
        }
    }
}

/* is_name_char
 *
 *   static int is_name_char(char c);
 *
 * Tests whether a character can appear in a name after its first character.
 *
 * Parameters
 *   c - the character
 *
 * Return value
 *   1 for a letter, a digit or an underscore, otherwise 0.
 */
static int is_name_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

/* scan_name
 *
 *   static void scan_name(Lexer *lx);
 *
 * Moves past a name: English letters, digits after the first character, _ and -. A - continues a name only when
 * a letter or _ comes right after it, so x-1 is a subtraction, as is i--, while my-value is one name, and
 * subtracting b from a is written a - b.
 *
 * Parameters
 *   lx - the lexer, positioned on the name's first character
 *
 * Return value
 *   None.
 */
static void scan_name(Lexer *lx)
{
    for (;;) {
        char c = lx->p[0];
        char after = lx->p[1];
        int letter_after = (after >= 'a' && after <= 'z') || (after >= 'A' && after <= 'Z') || after == '_';
        if (is_name_char(c) || (c == '-' && letter_after)) {
            advance(lx);
        } else {
            return;
        }
    }
}

/* read_escape
 *
 *   static char read_escape(Lexer *lx);
 *
 * Reads the character after a backslash, in a character or string literal.
 *
 * Parameters
 *   lx - the lexer, positioned on the character after the backslash
 *
 * Return value
 *   The byte it stands for. One of \n \t \0 \\ \' \".
 *
 * Errors
 *   A compile error for any other escape.
 */
static char read_escape(Lexer *lx)
{
    char c = *lx->p;
    char out = 0;
    switch (c) {
    case 'n': out = '\n'; break;
    case 't': out = '\t'; break;
    case '0': out = 0; break;
    case '\\': out = '\\'; break;
    case '\'': out = '\''; break;
    case '"': out = '"'; break;
    default: lex_fail(lx, "this escape does not exist", NULL);
    }
    advance(lx);
    return out;
}

/* lex_number
 *
 *   static void lex_number(Lexer *lx);
 *
 * Reads an integer, in decimal or with 0x, or a float, which has digits on both sides of its point. A
 * float keeps its spelling, to be converted later. 0..9 is two integers and a range.
 *
 * Parameters
 *   lx - the lexer, positioned on the first digit
 *
 * Return value
 *   None. The token is appended to the output.
 *
 * Errors
 *   A compile error for an integer above 2^64 - 1, or a number running straight into a name.
 */
static void lex_number(Lexer *lx)
{
    Token t;
    const char *start = lx->p;
    uint64_t v = 0;
    int base = 10;
    int too_large = 0;
    t.line = lx->line;
    t.col = lx->col;
    t.kind = T_INT;
    if (lx->p[0] == '0' && lx->p[1] == 'x') {
        base = 16;
        advance(lx);
        advance(lx);
    }
    for (;;) {
        char c = *lx->p;
        int d;
        if (c >= '0' && c <= '9') {
            d = c - '0';
        } else if (base == 16 && c >= 'a' && c <= 'f') {
            d = c - 'a' + 10;
        } else if (base == 16 && c >= 'A' && c <= 'F') {
            d = c - 'A' + 10;
        } else {
            break;
        }
        if (v > (UINT64_MAX - (uint64_t)d) / (uint64_t)base) {
            too_large = 1;
        }
        v = v * (uint64_t)base + (uint64_t)d;
        advance(lx);
    }
    if (base == 10 && lx->p[0] == '.' && lx->p[1] >= '0' && lx->p[1] <= '9') {
        t.kind = T_FLOAT;
        advance(lx);
        while (*lx->p >= '0' && *lx->p <= '9') {
            advance(lx);
        }
    }
    if (too_large && t.kind == T_INT) {
        lex_fail(lx, "this number does not fit in 64 bits", NULL);
    }
    if (is_name_char(*lx->p)) {
        lex_fail(lx, "a number cannot run into a name", NULL);
    }
    t.value = v;
    t.text = copy_range(start, (size_t)(lx->p - start));
    push(lx, &t);
}

/* expand_label
 *
 *   static int expand_label(Lexer *lx, const Token *name);
 *
 * Replaces a name with its label's tokens, if it has one. The new tokens take the position of the name, so
 * an error in them points at the use. The first of them remembers its label, so declaring that name can be
 * refused, while a name inside a label's value can still be declared, as in @LOOP (for (i64 i = 0; i < 3; i++)).
 *
 * Parameters
 *   lx   - the lexer
 *   name - the T_NAME token just read
 *
 * Return value
 *   1 if the name was a label and its tokens were appended, otherwise 0.
 */
static int expand_label(Lexer *lx, const Token *name)
{
    int i;
    int k;
    for (i = 0; i < lx->label_count; i = i + 1) {
        const Label *l = &lx->labels[i];
        if (strcmp(l->name, name->text) == 0) {
            for (k = 0; k < l->count; k = k + 1) {
                Token copy = l->tokens[k];
                copy.line = name->line;
                copy.col = name->col;
                push(lx, &copy);
                if (k == 0) {
                    lx->out.items[lx->out.count - 1].label = l->name;
                }
            }
            return 1;
        }
    }
    return 0;
}

/* lex_name
 *
 *   static void lex_name(Lexer *lx);
 *
 * Reads a name, which may turn out to be a keyword or a type.
 *
 * Parameters
 *   lx - the lexer, positioned on the first letter
 *
 * Return value
 *   None. The token is appended to the output.
 *
 * Errors
 *   A compile error for a type whose width C leaves to the platform, like long, since every integer type
 *   here states its width, and for return, which is written ret.
 *
 * Notes
 *   A name with a label is replaced by the label's tokens here, as soon as it is seen.
 */
static void lex_name(Lexer *lx)
{
    Token t;
    const char *start = lx->p;
    size_t i;
    t.line = lx->line;
    t.col = lx->col;
    t.kind = T_NAME;
    t.value = 0;
    scan_name(lx);
    t.text = copy_range(start, (size_t)(lx->p - start));
    for (i = 0; i < sizeof(KEYWORDS) / sizeof(KEYWORDS[0]); i = i + 1) {
        if (strcmp(t.text, KEYWORDS[i].word) == 0) {
            t.kind = KEYWORDS[i].kind;
        }
    }
    for (i = 0; i < sizeof(VAGUE_TYPES) / sizeof(VAGUE_TYPES[0]); i = i + 1) {
        if (strcmp(t.text, VAGUE_TYPES[i]) == 0) {
            mf_error(lx->file, t.line, t.col, "types state their width, so not|use i8 to i64, u8 to u64, f64 or bool", t.text);
        }
    }
    if (strcmp(t.text, "return") == 0) {
        mf_error(lx->file, t.line, t.col, "this is written ret, not", t.text);
    }
    if (t.kind == T_NAME && expand_label(lx, &t)) {
        return;
    }
    push(lx, &t);
}

/* lex_char
 *
 *   static void lex_char(Lexer *lx);
 *
 * Reads a character literal, like '#' or '\n', whose value is the byte.
 *
 * Parameters
 *   lx - the lexer, positioned on the opening quote
 *
 * Return value
 *   None. The token is appended to the output.
 *
 * Errors
 *   A compile error if it is empty, holds more than one byte, or does not end.
 */
static void lex_char(Lexer *lx)
{
    Token t;
    t.line = lx->line;
    t.col = lx->col;
    t.kind = T_CHAR;
    t.text = "";
    advance(lx);
    if (*lx->p == '\'' || *lx->p == '\n' || *lx->p == 0) {
        lex_fail(lx, "a character literal holds one byte", NULL);
    }
    if (*lx->p == '\\') {
        advance(lx);
        t.value = (uint64_t)(unsigned char)read_escape(lx);
    } else {
        t.value = (uint64_t)(unsigned char)*lx->p;
        advance(lx);
    }
    if (*lx->p != '\'') {
        lex_fail(lx, "a character literal holds one byte", NULL);
    }
    advance(lx);
    push(lx, &t);
}

/* lex_string
 *
 *   static void lex_string(Lexer *lx);
 *
 * Reads a string literal, with its escapes replaced by the bytes they stand for.
 *
 * Parameters
 *   lx - the lexer, positioned on the opening quote
 *
 * Return value
 *   None. The token is appended to the output, with its bytes in text and their count in value.
 *
 * Errors
 *   A compile error if it does not end on the same line.
 */
static void lex_string(Lexer *lx)
{
    Token t;
    const char *scan;
    char *bytes;
    size_t n = 0;
    t.line = lx->line;
    t.col = lx->col;
    t.kind = T_STRING;
    advance(lx);
    scan = lx->p;
    while (*scan != '"' && *scan != '\n' && *scan != 0) {
        scan = scan + (*scan == '\\' && scan[1] != 0 ? 2 : 1);
    }
    bytes = copy_range(lx->p, (size_t)(scan - lx->p));
    while (*lx->p != '"') {
        if (*lx->p == '\n' || *lx->p == 0) {
            lex_fail(lx, "this string does not end on its line", NULL);
        }
        if (*lx->p == '\\') {
            advance(lx);
            bytes[n] = read_escape(lx);
        } else {
            bytes[n] = *lx->p;
            advance(lx);
        }
        n = n + 1;
    }
    bytes[n] = 0;
    advance(lx);
    t.text = bytes;
    t.value = (uint64_t)n;
    push(lx, &t);
}

/* lex_symbol
 *
 *   static void lex_symbol(Lexer *lx);
 *
 * Reads punctuation, taking the longest match, so <= is one token and not two.
 *
 * Parameters
 *   lx - the lexer, positioned on the symbol
 *
 * Return value
 *   None. The token is appended to the output.
 *
 * Errors
 *   A compile error for a character that means nothing here.
 */
static void lex_symbol(Lexer *lx)
{
    static const struct { const char *s; TokenKind k; } TABLE[] = {
        {"..", T_DOTDOT}, {"++", T_INC}, {"--", T_DEC}, {"==", T_EQ}, {"!=", T_NE}, {"<=", T_LE}, {">=", T_GE}, {"<<", T_SHL}, {">>", T_SHR},
        {"(", T_LPAREN}, {")", T_RPAREN}, {"{", T_LBRACE}, {"}", T_RBRACE}, {"[", T_LBRACKET}, {"]", T_RBRACKET},
        {",", T_COMMA}, {";", T_SEMI}, {".", T_DOT}, {"?", T_QUESTION}, {"=", T_ASSIGN}, {"<", T_LT}, {">", T_GT},
        {"+", T_PLUS}, {"-", T_MINUS}, {"*", T_STAR}, {"/", T_SLASH}, {"%", T_PERCENT}, {"&", T_AMP},
        {"|", T_PIPE}, {"!", T_BANG}, {"^", T_CARET},
    };
    size_t i;
    for (i = 0; i < sizeof(TABLE) / sizeof(TABLE[0]); i = i + 1) {
        size_t n = strlen(TABLE[i].s);
        if (strncmp(lx->p, TABLE[i].s, n) == 0) {
            Token t;
            t.line = lx->line;
            t.col = lx->col;
            t.kind = TABLE[i].k;
            t.text = TABLE[i].s;
            t.value = 0;
            advance(lx);
            if (n == 2) {
                advance(lx);
            }
            push(lx, &t);
            return;
        }
    }
    {
        char one[2];
        one[0] = *lx->p;
        one[1] = 0;
        lex_fail(lx, "this character means nothing here", one);
    }
}

/* lex_one
 *
 *   static void lex_one(Lexer *lx);
 *
 * Reads one token, whatever kind it is.
 *
 * Parameters
 *   lx - the lexer, positioned on the token's first character
 *
 * Return value
 *   None. The token is appended to the output, or a label's tokens are.
 *
 * Errors
 *   A compile error for a byte outside ASCII, as code and names use English letters. Comments and strings may
 *   hold anything.
 */
static void lex_one(Lexer *lx)
{
    char c = *lx->p;
    if ((unsigned char)c >= 128) {
        lex_fail(lx, "names use English letters, digits, _ and -, and nothing else", NULL);
    }
    if (c >= '0' && c <= '9') {
        lex_number(lx);
    } else if (is_name_char(c)) {
        lex_name(lx);
    } else if (c == '\'') {
        lex_char(lx);
    } else if (c == '"') {
        lex_string(lx);
    } else {
        lex_symbol(lx);
    }
}

/* check_label_name
 *
 *   static void check_label_name(const Lexer *lx, const char *name);
 *
 * Refuses a label name that would break the language. A label replaces every later use of its name, so one
 * named if or i64 would make the language unusable. A name already used earlier in the file is refused too,
 * as its earlier uses would silently mean something else.
 *
 * Parameters
 *   lx   - the lexer
 *   name - the proposed name
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error for a keyword, a type, free, return, a label that already exists, or a name already used.
 *   A later declaration using the name is refused by the parser, as the name is then no longer a name.
 */
static void check_label_name(const Lexer *lx, const char *name)
{
    size_t i;
    int k;
    for (i = 0; i < sizeof(KEYWORDS) / sizeof(KEYWORDS[0]); i = i + 1) {
        if (strcmp(name, KEYWORDS[i].word) == 0) {
            lex_fail(lx, "a label cannot take the name of part of the language", name);
        }
    }
    for (i = 0; i < sizeof(VAGUE_TYPES) / sizeof(VAGUE_TYPES[0]); i = i + 1) {
        if (strcmp(name, VAGUE_TYPES[i]) == 0) {
            lex_fail(lx, "a label cannot take the name of part of the language", name);
        }
    }
    if (strcmp(name, "free") == 0 || strcmp(name, "return") == 0) {
        lex_fail(lx, "a label cannot take the name of part of the language", name);
    }
    for (k = 0; k < lx->label_count; k = k + 1) {
        if (strcmp(lx->labels[k].name, name) == 0) {
            lex_fail(lx, "this label already exists", name);
        }
    }
    for (k = 0; k < lx->out.count; k = k + 1) {
        if (lx->out.items[k].kind == T_NAME && strcmp(lx->out.items[k].text, name) == 0) {
            lex_fail(lx, "this name is already used above, so a label would change what only later uses mean", name);
        }
    }
    for (k = 0; k < lx->label_count; k = k + 1) {
        int m;
        for (m = 0; m < lx->labels[k].count; m = m + 1) {
            const Token *used = &lx->labels[k].tokens[m];
            if (used->kind == T_NAME && strcmp(used->text, name) == 0) {
                lex_fail(lx, "this name is already used above, so a label would change what only later uses mean", name);
            }
        }
    }
}

/* value_is_expression
 *
 *   static int value_is_expression(const Token *tokens, int count);
 *
 * Decides whether a label's value stands for a value, so that it stays grouped wherever it is used, or for
 * code, which is used exactly as written. Code starts with a keyword, a type or a brace, or holds an = or a ;
 * at its top level.
 *
 * Parameters
 *   tokens - the tokens between the value's parentheses
 *   count  - how many
 *
 * Return value
 *   1 for an expression, 0 for code or for nothing at all.
 */
static int value_is_expression(const Token *tokens, int count)
{
    int depth = 0;
    int i;
    if (count == 0) {
        return 0;
    }
    switch (tokens[0].kind) {
    case T_FOR: case T_WHILE: case T_IF: case T_ELSE: case T_RETURN: case T_BREAK: case T_CONTINUE:
    case T_SKIP: case T_TYPE: case T_LBRACE: case T_STRUCT: case T_GLOBAL: case T_HOST:
        return 0;
    default:
        break;
    }
    for (i = 0; i < count; i = i + 1) {
        TokenKind k = tokens[i].kind;
        if (k == T_LPAREN || k == T_LBRACKET || k == T_LBRACE) {
            depth = depth + 1;
        } else if (k == T_RPAREN || k == T_RBRACKET || k == T_RBRACE) {
            depth = depth - 1;
        } else if (depth == 0 && (k == T_ASSIGN || k == T_SEMI)) {
            return 0;
        }
    }
    return 1;
}

/* lex_label
 *
 *   static void lex_label(Lexer *lx);
 *
 * Reads a label definition, the analog of C's #define: @NAME, then its value in parentheses, which can be a
 * number, an expression or any code, and can span lines. A label takes no arguments. Labels used in the value
 * are replaced when it is defined, so a label cannot refer to itself or to a later one.
 *
 * Parameters
 *   lx - the lexer, positioned on the @
 *
 * Return value
 *   None. The label is recorded, and nothing is appended to the output.
 *
 * Errors
 *   A compile error if @ does not start its line, if it has no name, if the name is refused by
 *   check_label_name, if the value has no parentheses or they do not close, if anything follows them on the
 *   line, or if there are more than MAX_LABELS labels.
 *
 * Notes
 *   This replaces tokens, not text, so a label cannot paste part of a word. A value that is an expression keeps
 *   its parentheses, so after @SUM (1 + 2), SUM * 3 is 9, avoiding the trap in C. Code loses them. See
 *   value_is_expression.
 *
 * Example
 *   @WIDTH (320)
 *   @AREA (WIDTH * 200)
 *   @THREE_TIMES (for (i64 i = 0; i < 3; i++))
 *   THREE_TIMES { print(line); }
 */
static void lex_label(Lexer *lx)
{
    const char *start;
    char *name;
    int first = lx->out.count;
    int depth = 1;
    int scanned;
    int size;
    int keep;
    Label *l;
    if (first > 0 && lx->out.items[first - 1].line == lx->line) {
        lex_fail(lx, "a label definition starts its own line", NULL);
    }
    advance(lx);
    start = lx->p;
    scan_name(lx);
    if (lx->p == start || (*start >= '0' && *start <= '9')) {
        lex_fail(lx, "expected a label's name after @", NULL);
    }
    name = copy_range(start, (size_t)(lx->p - start));
    check_label_name(lx, name);
    if (lx->label_count == MAX_LABELS) {
        lex_fail(lx, "too many labels", NULL);
    }
    skip_space(lx);
    if (*lx->p != '(') {
        lex_fail(lx, "a label's value goes in parentheses", name);
    }
    advance(lx);
    scanned = first;
    while (depth > 0) {
        skip_space(lx);
        if (*lx->p == 0) {
            lex_fail(lx, "this label's value does not end", name);
        }
        lex_one(lx);
        while (scanned < lx->out.count) {
            TokenKind k = lx->out.items[scanned].kind;
            if (k == T_LPAREN) {
                depth = depth + 1;
            } else if (k == T_RPAREN) {
                depth = depth - 1;
            }
            scanned = scanned + 1;
        }
    }
    while (*lx->p == ' ' || *lx->p == '\t' || *lx->p == '\r') {
        advance(lx);
    }
    if (*lx->p != '\n' && *lx->p != 0 && !(lx->p[0] == '/' && lx->p[1] == '/')) {
        lex_fail(lx, "nothing can follow a label's value on its line", name);
    }
    size = lx->out.count - first - 1;
    keep = value_is_expression(lx->out.items + first, size) ? 2 : 0;
    l = &lx->labels[lx->label_count];
    l->name = name;
    l->count = size + keep;
    l->tokens = malloc((size_t)(size + keep + 1) * sizeof(Token));
    if (l->tokens == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    if (keep != 0) {
        Token open;
        open.kind = T_LPAREN;
        open.line = lx->line;
        open.col = lx->col;
        open.text = "(";
        open.value = 0;
        open.label = NULL;
        l->tokens[0] = open;
        l->tokens[size + 1] = lx->out.items[first + size];
    }
    if (size > 0) {
        memcpy(l->tokens + (keep != 0 ? 1 : 0), lx->out.items + first, (size_t)size * sizeof(Token));
    }
    lx->out.count = first;
    lx->label_count = lx->label_count + 1;
}

/* lex_source
 *
 *   void lex_source(const char *file, const char *src, TokenList *out);
 *
 * Turns source text into tokens, added to what earlier calls produced, so that files named together share one stream and one set of labels.
 * Whitespace and comments are dropped. Each file ends with T_EOF.
 *
 * Parameters
 *   file - the file's name, for error messages
 *   src  - the source, terminated by a zero byte
 *   out  - receives the tokens, which last as long as the compiler runs
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error for anything the lexer refuses. See lex_number, lex_name, lex_char, lex_string,
 *   lex_symbol, lex_label and skip_space.
 *
 * Example
 *   lex_source("a.mfahr", "i64 x = 0..3;", &tokens) gives i64, x, =, 0, .., 3, ;, and T_EOF.
 */
void lex_source(const char *file, const char *src, TokenList *out)
{
    static Lexer lx;
    Token end;
    remember_source(file, src);
    lx.file = file;
    lx.p = src;
    lx.line = 1;
    lx.col = 1;
    for (;;) {
        skip_space(&lx);
        if (*lx.p == 0) {
            break;
        }
        if (*lx.p == '@') {
            lex_label(&lx);
        } else {
            lex_one(&lx);
        }
    }
    end.kind = T_EOF;
    end.line = lx.line;
    end.col = lx.col;
    end.text = "end of file";
    end.value = 0;
    push(&lx, &end);
    *out = lx.out;
}

/* token_name
 *
 *   const char *token_name(TokenKind kind);
 *
 * Gives a token kind's name, for error messages that say what was expected.
 *
 * Parameters
 *   kind - the kind
 *
 * Return value
 *   The spelling for a fixed token, like "{", and a description otherwise, like "a name".
 */
const char *token_name(TokenKind kind)
{
    switch (kind) {
    case T_NAME: return "a name";
    case T_INT: return "a number";
    case T_LPAREN: return "(";
    case T_RPAREN: return ")";
    case T_LBRACE: return "{";
    case T_RBRACE: return "}";
    case T_LBRACKET: return "[";
    case T_RBRACKET: return "]";
    case T_SEMI: return ";";
    case T_COMMA: return ",";
    case T_ASSIGN: return "=";
    case T_DOTDOT: return "..";
    case T_IN: return "in";
    case T_UNDEFINED: return "Undefined";
    case T_LT: return "<";
    case T_GT: return ">";
    case T_EOF: return "the end of the file";
    default: return "something else";
    }
}
