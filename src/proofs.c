/* Proofs in a program: spec, theorem and example items, taken out before lexing and written, with the program's labels and its functions
   inside the slice, to a file for nanoFahr's prover. See docs/prover.md. */
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ast.h"

static const char *const ITEM_WORDS[] = {"spec", "theorem", "example"};

/* The prover's keywords, which a label or a function cannot be named in its file. */
static const char *const FP_KEYWORDS[] = {
    "spec", "theorem", "example", "assert", "requires", "ensures", "decreases", "invariant", "have", "by", "if", "else", "match", "return",
    "let", "in", "forall", "exists", "where", "and", "or", "not", "implies", "true", "false", "with", "fn", "import", "for", "while",
    "contradiction", "read", "write", "subset"};

typedef struct {
    char *p;
    size_t len;
    size_t cap;
} Buf;

#define MAX_CLAUSES 1024
#define MAX_LOOPS 256
#define MAX_SLICED 1024

/* An invariant or decreases clause of a loop, taken out of the program text. */
typedef struct {
    const char *file;
    int line;
    int col;
    int decreases;      /* 1 for decreases, 0 for invariant */
    char *text;         /* the expression, in the prover's syntax, on one line */
    int claimed;        /* set when a loop takes it */
} Clause;

static Clause clauses[MAX_CLAUSES];
static int clause_count;

/* The functions already written into the slice, in the order of the file: a function in the slice can call these. */
static const char *sliced[MAX_SLICED];
static int sliced_count;

/* The source text, after proofs_take, to find where a block ends. */
static const char *source_text;

/* ", W, H" for the labels written as specs, so that the loops' checks can use what they are. */
static Buf label_facts;

/* The labels' values, in the order of label_facts, for a check that relates a number a test compares with to the label it is. */
#define MAX_LABELS 256
static unsigned long long label_values[MAX_LABELS];
static int label_count;

/* buf_add
 *
 *   static void buf_add(Buf *b, const char *s);
 *
 * Appends text to a growing buffer, which stays terminated by a zero byte.
 *
 * Parameters
 *   b - the buffer, zeroed before its first use
 *   s - the text
 *
 * Return value
 *   None.
 *
 * Errors
 *   Exits with status 1 when out of memory.
 */
static void buf_add(Buf *b, const char *s)
{
    size_t n = strlen(s);
    if (b->len + n + 1 > b->cap) {
        b->cap = (b->len + n + 1) * 2 + 64;
        b->p = realloc(b->p, b->cap);
        if (b->p == NULL) {
            fprintf(stderr, "out of memory\n");
            exit(1);
        }
    }
    memcpy(b->p + b->len, s, n + 1);
    b->len = b->len + n;
}

/* buf_printf
 *
 *   static void buf_printf(Buf *b, const char *format, ...);
 *
 * Appends formatted text to a growing buffer.
 *
 * Parameters
 *   b      - the buffer
 *   format - a printf format
 *
 * Return value
 *   None.
 *
 * Errors
 *   Exits with status 1 when out of memory.
 */
static void buf_printf(Buf *b, const char *format, ...)
{
    va_list ap;
    int n;
    char *tmp;
    va_start(ap, format);
    n = vsnprintf(NULL, 0, format, ap);
    va_end(ap);
    tmp = malloc((size_t)(n < 0 ? 0 : n) + 1);
    if (tmp == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    va_start(ap, format);
    vsnprintf(tmp, (size_t)(n < 0 ? 0 : n) + 1, format, ap);
    va_end(ap);
    buf_add(b, tmp);
    free(tmp);
}

/* starts_word
 *
 *   static int starts_word(const char *p, const char *word);
 *
 * Tests whether the text starts with a word, followed by something that cannot continue a name.
 *
 * Parameters
 *   p    - the text
 *   word - the word
 *
 * Return value
 *   1 if it does, otherwise 0.
 */
static int starts_word(const char *p, const char *word)
{
    size_t n = strlen(word);
    char c;
    if (strncmp(p, word, n) != 0) {
        return 0;
    }
    c = p[n];
    return !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-');
}

/* comment_line
 *
 *   static int comment_line(const char *p);
 *
 * Tests whether a line holds a // comment and nothing else.
 *
 * Parameters
 *   p - the line's first character
 *
 * Return value
 *   1 if it does, otherwise 0.
 */
static int comment_line(const char *p)
{
    while (*p == ' ' || *p == '\t') {
        p = p + 1;
    }
    return p[0] == '/' && p[1] == '/';
}

/* take_clause
 *
 *   static size_t take_clause(const char *file, char *src, size_t at, int line, int *next_line);
 *
 * Takes a loop's invariant or decreases clause out of the program text, and keeps it. A clause starts with its word at the start of a line, between
 * a loop's condition and its body, and runs to the end of its line, or to a { that ends the line, which stays: the loop's body. It goes on over the
 * next lines that are indented further than its word, unless one starts with {, invariant or decreases. A // comment in it is dropped, and
 * its spaces and line ends become single spaces. The clause's text becomes spaces.
 *
 * Parameters
 *   file      - the file's name
 *   src       - its text, changed in place
 *   at        - where the clause's word starts
 *   line      - the line it is on
 *   next_line - receives the line after the clause
 *
 * Return value
 *   Where the program text goes on after the clause.
 *
 * Errors
 *   A compile error past MAX_CLAUSES clauses.
 */
static size_t take_clause(const char *file, char *src, size_t at, int line, int *next_line)
{
    Buf text = {NULL, 0, 0};
    Clause *c;
    size_t p = at;
    size_t brace_at = 0;
    size_t col = at;
    int decreases = starts_word(src + at, "decreases");
    while (col > 0 && src[col - 1] != '\n') {
        col = col - 1;
    }
    if (clause_count == MAX_CLAUSES) {
        mf_error(file, line, (int)(at - col) + 1, "too many invariant and decreases clauses", NULL);
    }
    c = &clauses[clause_count];
    clause_count = clause_count + 1;
    c->file = file;
    c->line = line;
    c->col = (int)(at - col) + 1;
    c->decreases = decreases;
    c->claimed = 0;
    buf_add(&text, "");
    p = at + 9;   /* invariant and decreases both have 9 letters */
    for (;;) {
        size_t start = p;
        size_t end;
        size_t last;
        int brace = 0;
        while (src[p] != 0 && src[p] != '\n' && !(src[p] == '/' && src[p + 1] == '/')) {
            p = p + 1;
        }
        end = p;
        while (src[p] != 0 && src[p] != '\n') {
            p = p + 1;
        }
        last = end;
        while (last > start && (src[last - 1] == ' ' || src[last - 1] == '\t' || src[last - 1] == '\r')) {
            last = last - 1;
        }
        if (last > start && src[last - 1] == '{') {
            brace = 1;
            last = last - 1;
            brace_at = last;
        }
        {
            char *piece = malloc(last - start + 2);
            if (piece == NULL) {
                fprintf(stderr, "out of memory\n");
                exit(1);
            }
            memcpy(piece, src + start, last - start);
            piece[last - start] = ' ';
            piece[last - start + 1] = 0;
            buf_add(&text, piece);
            free(piece);
        }
        /* Blank it, all but a { that opens the body. */
        {
            size_t k;
            size_t from = start == at + 9 ? at : start;
            for (k = from; k < p; k = k + 1) {
                if (!(brace && k == last)) {
                    src[k] = ' ';
                }
            }
        }
        if (brace || src[p] == 0) {
            break;
        }
        /* The next line goes on with the clause, unless it starts with {, invariant or decreases. */
        {
            size_t q = p + 1;
            while (src[q] == ' ' || src[q] == '\t') {
                q = q + 1;
            }
            if (src[q] == '{' || src[q] == '\n' || src[q] == 0 || (int)(q - p - 1) + 1 <= c->col ||
                starts_word(src + q, "invariant") || starts_word(src + q, "decreases")) {
                break;
            }
            p = p + 1;
            line = line + 1;
        }
    }
    /* One line, single spaces. */
    {
        char *r = text.p;
        char *w = text.p;
        int space = 1;
        for (; *r != 0; r = r + 1) {
            int is_space = *r == ' ' || *r == '\t' || *r == '\r';
            if (!is_space) {
                *w = *r;
                w = w + 1;
            } else if (!space) {
                *w = ' ';
                w = w + 1;
            }
            space = is_space;
        }
        while (w > text.p && w[-1] == ' ') {
            w = w - 1;
        }
        *w = 0;
    }
    c->text = text.p;
    *next_line = line;
    return brace_at != 0 ? brace_at : p;
}

/* proofs_take
 *
 *   char *proofs_take(const char *file, char *src);
 *
 * Takes the proof items out of a source file, before it is lexed. An item starts with spec, theorem or example at the start of a line, outside any
 * braces, and ends with the first line after it that starts with }. Its text is blanked in src, every character but the line ends becoming a space,
 * so the program's lines do not move and the program compiles as if the items were not there. The // lines just above an item stay in src, as
 * comments, and are copied too, as the item's comment.
 *
 * Parameters
 *   file - the file's name, for errors
 *   src  - its text, changed in place
 *
 * Return value
 *   The items' text, with as many lines as src, holding only the items and their comments: line n of it is line n of the file.
 *
 * Errors
 *   A compile error for an item with no line starting with } to end it.
 */
char *proofs_take(const char *file, char *src)
{
    size_t len = strlen(src);
    char *out = malloc(len + 1);
    char *original = malloc(len + 1);
    size_t i = 0;
    int depth = 0;
    int line = 1;
    if (out == NULL || original == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    memcpy(original, src, len + 1);
    remember_source(file, original);
    for (i = 0; i < len; i = i + 1) {
        out[i] = src[i] == '\n' ? '\n' : ' ';
    }
    out[len] = 0;
    i = 0;
    while (i < len) {
        int at_line_start = i == 0 || src[i - 1] == '\n';
        size_t k;
        int item = 0;
        if (at_line_start && depth == 0) {
            for (k = 0; k < sizeof ITEM_WORDS / sizeof ITEM_WORDS[0]; k = k + 1) {
                if (starts_word(src + i, ITEM_WORDS[k])) {
                    item = 1;
                }
            }
        }
        if (at_line_start && depth > 0) {
            size_t j = i;
            while (src[j] == ' ' || src[j] == '\t') {
                j = j + 1;
            }
            if (starts_word(src + j, "invariant") || starts_word(src + j, "decreases")) {
                i = take_clause(file, src, j, line, &line);
                continue;
            }
        }
        if (item) {
            size_t start = i;
            size_t end = i;
            size_t above = i;
            int start_line = line;
            /* The comment just above it. */
            while (above > 0) {
                size_t prev = above - 1;
                while (prev > 0 && src[prev - 1] != '\n') {
                    prev = prev - 1;
                }
                if (!comment_line(src + prev)) {
                    break;
                }
                above = prev;
            }
            memcpy(out + above, src + above, start - above);
            /* The end: the first later line that starts with }. */
            for (;;) {
                while (end < len && src[end] != '\n') {
                    end = end + 1;
                }
                if (end == len) {
                    mf_error(file, start_line, 1, "this proof item has no line starting with } to end it", NULL);
                }
                end = end + 1;
                line = line + 1;
                if (src[end] == '}') {
                    end = end + 1;
                    break;
                }
            }
            memcpy(out + start, src + start, end - start);
            for (k = start; k < end; k = k + 1) {
                if (src[k] != '\n') {
                    src[k] = ' ';
                }
            }
            i = end;
            continue;
        }
        /* Program text: only braces, comments, strings and characters matter, to know when it is outside every brace. */
        if (src[i] == '/' && src[i + 1] == '/') {
            while (i < len && src[i] != '\n') {
                i = i + 1;
            }
            continue;
        }
        if (src[i] == '/' && src[i + 1] == '*') {
            i = i + 2;
            while (i < len && !(src[i] == '*' && src[i + 1] == '/')) {
                if (src[i] == '\n') {
                    line = line + 1;
                }
                i = i + 1;
            }
            i = i + 2;
            continue;
        }
        if (src[i] == '"' || src[i] == '\'') {
            char q = src[i];
            i = i + 1;
            while (i < len && src[i] != q && src[i] != '\n') {
                i = i + (src[i] == '\\' ? 2 : 1);
            }
            i = i + 1;
            continue;
        }
        if (src[i] == '{') {
            depth = depth + 1;
        } else if (src[i] == '}' && depth > 0) {
            depth = depth - 1;
        } else if (src[i] == '\n') {
            line = line + 1;
        }
        i = i + 1;
    }
    return out;
}

/* ---- Functions as the slice's syntax trees ---- */

#define MAX_LOCALS 256
#define MAX_LOOP_CHECKS 64

typedef struct {
    const char *name;
    int slot;
    int array;      /* a read-only array: its value is Arr of its elements */
} Local;

typedef struct {
    const char *func;
    Local locals[MAX_LOCALS];
    int local_count;
    int slots;
    int loops;
    int last_loop;                  /* the number of the loop slice_loop wrote last */
    int loop_inv[MAX_LOOPS];        /* for each loop's number: it has an invariant or decreases, and its checks are written */
    int loop_measure[MAX_LOOPS];    /* it has a decreases */
    int arrays;                     /* it has an array parameter */
    Buf specs;                  /* the loops' specs, each before any that uses it */
    int at_line[MAX_LOOP_CHECKS];   /* what goes on a clause's line: the invariant, the measure, and their checks */
    Buf at_text[MAX_LOOP_CHECKS];
    int at_count;
    const char *why;            /* why the function is not in the slice */
    const Node *where;
} Slice;

/* refuse
 *
 *   static int refuse(Slice *s, const Node *n, const char *why);
 *
 * Records why a function is left out of the slice, the first time only.
 *
 * Parameters
 *   s   - the translation
 *   n   - the node that is not in the slice
 *   why - what about it
 *
 * Return value
 *   0, so a translation can return it.
 */
static int refuse(Slice *s, const Node *n, const char *why)
{
    if (s->why == NULL) {
        s->why = why;
        s->where = n;
    }
    return 0;
}

/* plain_i64
 *
 *   static int plain_i64(const Node *type);
 *
 * Tests whether a type is i64 with nothing more: not an array, not modulo, not a range.
 *
 * Parameters
 *   type - an N_TYPE
 *
 * Return value
 *   1 if it is, otherwise 0.
 */
static int plain_i64(const Node *type)
{
    return type != NULL && type->kind == N_TYPE && strcmp(type->text, "i64") == 0 && type->a == NULL && type->c == NULL &&
           type->d == NULL && type->flag == 0;
}

/* i64_type
 *
 *   static int i64_type(const Node *type);
 *
 * Tests whether a parameter's or a local's type is i64, with or without a range. A range is proved by the checker wherever it is written, and
 * changes nothing about what the body does; a parameter's is proved by the caller, so a theorem about the function takes it as a requires.
 *
 * Parameters
 *   type - an N_TYPE
 *
 * Return value
 *   1 if it is, otherwise 0.
 */
static int i64_type(const Node *type)
{
    return type != NULL && type->kind == N_TYPE && strcmp(type->text, "i64") == 0 && type->a == NULL && type->flag == 0;
}

/* find_entry
 *
 *   static const Local *find_entry(const Slice *s, const char *name);
 *
 * Finds the innermost local with a name.
 *
 * Parameters
 *   s    - the translation
 *   name - the name
 *
 * Return value
 *   The local, or NULL if no local has the name.
 */
static const Local *find_entry(const Slice *s, const char *name)
{
    int i;
    for (i = s->local_count - 1; i >= 0; i = i - 1) {
        if (strcmp(s->locals[i].name, name) == 0) {
            return &s->locals[i];
        }
    }
    return NULL;
}

/* find_local
 *
 *   static int find_local(const Slice *s, const char *name);
 *
 * Finds the slot of the innermost local with a name, if it is a number, not an array.
 *
 * Parameters
 *   s    - the translation
 *   name - the name
 *
 * Return value
 *   The slot, or -1 if no local that is a number has the name.
 */
static int find_local(const Slice *s, const char *name)
{
    const Local *l = find_entry(s, name);
    return l != NULL && !l->array ? l->slot : -1;
}

/* declare
 *
 *   static int declare(Slice *s, const Node *n, const char *name, int array);
 *
 * Gives a new local the next slot. Every declaration has its own, so a local that goes out of scope never shares one with a later local.
 *
 * Parameters
 *   s     - the translation
 *   n     - the declaration, for the reason if there are too many
 *   name  - the local's name
 *   array - 1 for a read-only array, 0 for a number
 *
 * Return value
 *   Its slot, or -1 with the reason recorded.
 */
static int declare(Slice *s, const Node *n, const char *name, int array)
{
    if (s->local_count == MAX_LOCALS) {
        refuse(s, n, "it has too many locals");
        return -1;
    }
    s->locals[s->local_count].name = name;
    s->locals[s->local_count].slot = s->slots;
    s->locals[s->local_count].array = array;
    s->local_count = s->local_count + 1;
    s->slots = s->slots + 1;
    return s->slots - 1;
}

static int slice_exp(Slice *s, const Node *e, Buf *out);

/* slice_array
 *
 *   static int slice_array(Slice *s, const Node *e, Buf *out);
 *
 * Writes an array, or a row of one, as the slice's exp: an array local is Var(slot), and a[i], where a is one, is Index(a, i).
 *
 * Parameters
 *   s   - the translation
 *   e   - the array's expression
 *   out - receives its text
 *
 * Return value
 *   1, or 0 with the reason recorded.
 */
static int slice_array(Slice *s, const Node *e, Buf *out)
{
    if (e->kind == N_NAME) {
        const Local *l = find_entry(s, e->text);
        if (l == NULL || !l->array) {
            return refuse(s, e, "it reads an element of something other than an array parameter");
        }
        buf_printf(out, "Var(%d)", l->slot);
        return 1;
    }
    if (e->kind == N_INDEX) {
        buf_add(out, "Index(");
        if (!slice_array(s, e->a, out)) {
            return 0;
        }
        buf_add(out, ", ");
        if (!slice_exp(s, e->b, out)) {
            return 0;
        }
        buf_add(out, ")");
        return 1;
    }
    return refuse(s, e, "it reads an element of something other than an array parameter");
}

/* slice_exp
 *
 *   static int slice_exp(Slice *s, const Node *e, Buf *out);
 *
 * Writes an expression as the slice's exp: a number, a local, +, - and * of those, and an element of an array, as a u8 or cast to i64,
 * which changes nothing about its value.
 *
 * Parameters
 *   s   - the translation
 *   e   - the expression
 *   out - receives its text, such as Bin(Plus, Var(2), Const(1))
 *
 * Return value
 *   1, or 0 with the reason recorded if it is not in the slice.
 */
static int slice_exp(Slice *s, const Node *e, Buf *out)
{
    if (e->kind == N_INT) {
        buf_printf(out, "Const(%llu)", (unsigned long long)e->value);
        return 1;
    }
    if (e->kind == N_UNARY && strcmp(e->text, "-") == 0 && e->a->kind == N_INT) {
        buf_printf(out, "Const(-%llu)", (unsigned long long)e->a->value);
        return 1;
    }
    if (e->kind == N_NAME) {
        int slot = find_local(s, e->text);
        if (slot < 0) {
            return refuse(s, e, find_entry(s, e->text) != NULL ? "it uses an array other than by reading an element or passing it to a call"
                                                                 : "it uses a name that is not one of its locals");
        }
        buf_printf(out, "Var(%d)", slot);
        return 1;
    }
    if (e->kind == N_INDEX) {
        if (e->type == NULL || e->type->kind != TY_U8) {
            return refuse(s, e, "it reads a row of an array, or an element that is not a u8, other than to pass it to a call");
        }
        return slice_array(s, e, out);
    }
    if (e->kind == N_CAST && e->a->kind == N_INDEX && plain_i64(e->b)) {
        return slice_exp(s, e->a, out);
    }
    if (e->kind == N_BINARY && (strcmp(e->text, "+") == 0 || strcmp(e->text, "-") == 0 || strcmp(e->text, "*") == 0)) {
        const char *op;
        if (e->type != NULL && e->type->kind != TY_I64 && e->type->kind != TY_LITERAL) {
            return refuse(s, e, "it computes in a type other than i64");
        }
        op = e->text[0] == '+' ? "Plus" : e->text[0] == '-' ? "Minus" : "Times";
        buf_printf(out, "Bin(%s, ", op);
        if (!slice_exp(s, e->a, out)) {
            return 0;
        }
        buf_add(out, ", ");
        if (!slice_exp(s, e->b, out)) {
            return 0;
        }
        buf_add(out, ")");
        return 1;
    }
    if (e->kind == N_CALL) {
        return refuse(s, e, "it calls a function inside an expression, not as the whole value of a declaration or an assignment");
    }
    return refuse(s, e, "it computes something other than +, - and * of numbers, locals and array elements");
}

/* slice_cond
 *
 *   static int slice_cond(Slice *s, const Node *e, Buf *out, int *negated);
 *
 * Writes a condition as the slice's cond: a < b, a > b, which is b < a, or a == b. Where negated is not NULL, also a != b, a <= b and
 * a >= b, as the cond they are the opposite of: a == b, b < a and a < b.
 *
 * Parameters
 *   s       - the translation
 *   e       - the condition
 *   out     - receives its text
 *   negated - receives 1 if what is written is the opposite of the condition, else 0; or NULL where only <, > and == are allowed
 *
 * Return value
 *   1, or 0 with the reason recorded.
 */
static int slice_cond(Slice *s, const Node *e, Buf *out, int *negated)
{
    const Node *l;
    const Node *r;
    int same;
    int swap;
    int neg;
    if (e->kind != N_BINARY) {
        return refuse(s, e, "it tests something other than <, > or ==");
    }
    if (strcmp(e->text, "<") == 0 || strcmp(e->text, ">") == 0 || strcmp(e->text, "==") == 0) {
        neg = 0;
        same = e->text[0] == '=';
        swap = e->text[0] == '>';
    } else if (negated != NULL && (strcmp(e->text, "!=") == 0 || strcmp(e->text, "<=") == 0 || strcmp(e->text, ">=") == 0)) {
        neg = 1;
        same = e->text[0] == '!';
        swap = e->text[0] == '<';
    } else {
        return refuse(s, e, negated != NULL ? "it tests something other than <, >, ==, !=, <= or >="
                                            : "a loop tests something other than <, > or ==");
    }
    if (negated != NULL) {
        *negated = neg;
    }
    l = swap ? e->b : e->a;
    r = swap ? e->a : e->b;
    buf_add(out, same ? "Same(" : "Less(");
    if (!slice_exp(s, l, out)) {
        return 0;
    }
    buf_add(out, ", ");
    if (!slice_exp(s, r, out)) {
        return 0;
    }
    buf_add(out, ")");
    return 1;
}

/* slice_call
 *
 *   static int slice_call(Slice *s, const Node *call, int slot, Buf *out);
 *
 * Writes a call whose value goes into a local as the slice's Call(slot, g_body, g_result, [arguments]): the function called is one written
 * into the slice before this one, and an argument is an expression, an array parameter or a row of one.
 *
 * Parameters
 *   s    - the translation
 *   call - the N_CALL
 *   slot - the local that receives the value
 *   out  - receives the text
 *
 * Return value
 *   1, or 0 with the reason recorded.
 */
static int slice_call(Slice *s, const Node *call, int slot, Buf *out)
{
    const Node *a;
    int i;
    int found = 0;
    for (i = 0; i < sliced_count; i = i + 1) {
        if (strcmp(sliced[i], call->text) == 0) {
            found = 1;
        }
    }
    if (!found) {
        return refuse(s, call, "it calls a function that is not in the slice, or comes after it in the file");
    }
    buf_printf(out, "Call(%d, %s_body, %s_result, [", slot, call->text, call->text);
    for (a = call->a; a != NULL; a = a->next) {
        int ok;
        if (a != call->a) {
            buf_add(out, ", ");
        }
        if (a->type != NULL && a->type->kind == TY_ARRAY) {
            ok = slice_array(s, a, out);
        } else {
            ok = slice_exp(s, a, out);
        }
        if (!ok) {
            return 0;
        }
    }
    buf_add(out, "])");
    return 1;
}

static int slice_stmt(Slice *s, const Node *n, Buf *out);
static int slice_stmts(Slice *s, const Node *first, const Node *stop, const Node *extra, Buf *out);

/* holds_loop
 *
 *   static int holds_loop(const Node *n);
 *
 * Tests whether one statement is a loop or holds one.
 *
 * Parameters
 *   n - the statement, or NULL
 *
 * Return value
 *   1 if it does, otherwise 0.
 */
static int holds_loop(const Node *n)
{
    const Node *k;
    if (n == NULL || n->kind == N_EXPR) {
        return 0;
    }
    if (n->kind == N_WHILE || n->kind == N_FOR) {
        return 1;
    }
    for (k = n->a; k != NULL; k = k->next) {
        if (holds_loop(k)) {
            return 1;
        }
    }
    for (k = n->b; k != NULL; k = k->next) {
        if (holds_loop(k)) {
            return 1;
        }
    }
    for (k = n->c; k != NULL; k = k->next) {
        if (holds_loop(k)) {
            return 1;
        }
    }
    return holds_loop(n->d);
}

/* has_loop
 *
 *   static int has_loop(const Node *n);
 *
 * Tests whether a statement, or any after it in its list, holds a loop.
 *
 * Parameters
 *   n - the first statement, or NULL
 *
 * Return value
 *   1 if one does, otherwise 0.
 */
static int has_loop(const Node *n)
{
    for (; n != NULL; n = n->next) {
        if (holds_loop(n)) {
            return 1;
        }
    }
    return 0;
}

/* assigns
 *
 *   static int assigns(const Node *n, const char *name);
 *
 * Tests whether a statement, or any after it in its list, assigns to a name, or steps it with ++ or --.
 *
 * Parameters
 *   n    - the first statement, or NULL
 *   name - the name
 *
 * Return value
 *   1 if one does, otherwise 0.
 */
static int assigns(const Node *n, const char *name)
{
    for (; n != NULL; n = n->next) {
        if ((n->kind == N_ASSIGN || n->kind == N_STEP) && n->a != NULL && n->a->kind == N_NAME && strcmp(n->a->text, name) == 0) {
            return 1;
        }
        if (n->kind != N_EXPR && n->kind != N_INT && (assigns(n->a, name) || assigns(n->b, name) || assigns(n->c, name) ||
                                                       assigns(n->d, name))) {
            return 1;
        }
    }
    return 0;
}

/* mentions
 *
 *   static int mentions(const char *text, const char *name);
 *
 * Tests whether a clause's text uses a name, as a whole word.
 *
 * Parameters
 *   text - the clause
 *   name - the name
 *
 * Return value
 *   1 if it does, otherwise 0.
 */
static int mentions(const char *text, const char *name)
{
    size_t n = strlen(name);
    const char *p;
    for (p = strstr(text, name); p != NULL; p = strstr(p + 1, name)) {
        char before = p == text ? ' ' : p[-1];
        char after = p[n];
        int word_before = (before >= 'a' && before <= 'z') || (before >= 'A' && before <= 'Z') || (before >= '0' && before <= '9') ||
                          before == '_' || before == '\'';
        int word_after = (after >= 'a' && after <= 'z') || (after >= 'A' && after <= 'Z') || (after >= '0' && after <= '9') ||
                         after == '_' || after == '\'';
        if (!word_before && !word_after) {
            return 1;
        }
    }
    return 0;
}

/* in_scope
 *
 *   static int in_scope(const Slice *s, int i);
 *
 * Tests whether the i-th local recorded is the innermost one of its name, so the one a name means here.
 *
 * Parameters
 *   s - the translation
 *   i - the local's index
 *
 * Return value
 *   1 if it is, otherwise 0.
 */
static int in_scope(const Slice *s, int i)
{
    int k;
    for (k = i + 1; k < s->local_count; k = k + 1) {
        if (strcmp(s->locals[k].name, s->locals[i].name) == 0) {
            return 0;
        }
    }
    return 1;
}

/* bind_locals
 *
 *   static void bind_locals(const Slice *s, const char *text, Buf *names, Buf *facts);
 *
 * Gives a clause's names their values: for each local in scope that the clause uses, int NAME for an exists, and e(SLOT) == Num(NAME); or,
 * for an array, value NAME and e(SLOT) == NAME.
 *
 * Parameters
 *   s     - the translation, at the loop
 *   text  - the clause's text
 *   names - receives int a, int b, or nothing
 *   facts - receives e(0) == Num(a) and e(2) == Num(b), or nothing
 *
 * Return value
 *   None.
 */
static void bind_locals(const Slice *s, const char *text, Buf *names, Buf *facts)
{
    int i;
    for (i = 0; i < s->local_count; i = i + 1) {
        if (in_scope(s, i) && mentions(text, s->locals[i].name)) {
            const char *name = s->locals[i].name;
            int slot = s->locals[i].slot;
            if (s->locals[i].array) {
                buf_printf(names, "%svalue %s", names->len > 0 ? ", " : "", name);
                buf_printf(facts, "%se(%d) == %s", facts->len > 0 ? " and " : "", slot, name);
            } else {
                buf_printf(names, "%sint %s", names->len > 0 ? ", " : "", name);
                buf_printf(facts, "%se(%d) == Num(%s)", facts->len > 0 ? " and " : "", slot, name);
            }
        }
    }
}

/* end_line
 *
 *   static int end_line(const Node *block);
 *
 * Finds the line of the } that ends a block, in the source text, past comments, strings and characters.
 *
 * Parameters
 *   block - an N_BLOCK, at its {
 *
 * Return value
 *   The line, or the block's own line if the text is not there.
 */
static int end_line(const Node *block)
{
    const char *p = source_text;
    int line = 1;
    int col = 1;
    int depth = 0;
    if (p == NULL) {
        return block->line;
    }
    while (*p != 0 && !(line == block->line && col == block->col)) {
        if (*p == '\n') {
            line = line + 1;
            col = 1;
        } else {
            col = col + 1;
        }
        p = p + 1;
    }
    if (*p != '{') {
        return block->line;
    }
    for (; *p != 0; p = p + 1) {
        if (p[0] == '/' && p[1] == '/') {
            while (p[1] != 0 && p[1] != '\n') {
                p = p + 1;
            }
        } else if (p[0] == '/' && p[1] == '*') {
            p = p + 1;
            while (p[1] != 0 && !(p[0] == '*' && p[1] == '/')) {
                p = p + 1;
                if (*p == '\n') {
                    line = line + 1;
                }
            }
            p = p + 1;
        } else if (*p == '"' || *p == '\'') {
            char q = *p;
            while (p[1] != 0 && p[1] != q && p[1] != '\n') {
                p = p + (p[1] == '\\' && p[2] != 0 ? 2 : 1);
            }
            p = p + 1;
        } else if (*p == '\n') {
            line = line + 1;
        } else if (*p == '{') {
            depth = depth + 1;
        } else if (*p == '}') {
            depth = depth - 1;
            if (depth == 0) {
                return line;
            }
        }
        if (*p == 0) {
            break;
        }
    }
    return block->line;
}

/* What a loop check's facts_list gives. */
enum {
    FACTS_RULES = 1,  /* the rules for the statements the body has, runs_if for an If */
    FACTS_COND = 2,   /* the same, with runs_if_cond for an If, to split on its condition */
    FACTS_VALUES = 4, /* update, the arithmetic, the grids' rules: what the values the body leaves are */
    FACTS_LABELS = 8, /* the labels the invariant and the measure use */
    FACTS_TESTED = 16 /* the labels whose numbers body, here a test, compares with */
};

/* counts_step
 *
 *   static int counts_step(const Slice *s, const char *inv, const char *stmt, const char *count);
 *
 * Tests whether an invariant counts with count, as row_nonzero(board, y, x), up to a local that a statement assigns, so that a proof of the
 * invariant after it needs the count's next step.
 *
 * Parameters
 *   s     - the translation, with the locals in scope
 *   inv   - the invariant
 *   stmt  - the statement, as the slice's stmt
 *   count - the count's name
 *
 * Return value
 *   1 if it does, otherwise 0.
 */
static int counts_step(const Slice *s, const char *inv, const char *stmt, const char *count)
{
    const char *p;
    size_t n = strlen(count);
    for (p = strstr(inv, count); p != NULL; p = strstr(p + n, count)) {
        char args[256];
        size_t k = 0;
        int depth = 0;
        int i;
        const char *q = p + n;
        if (*q != '(' || (p > inv && (p[-1] == '_' || isalnum((unsigned char)p[-1])))) {
            continue;
        }
        for (; *q != 0 && k + 1 < sizeof args; q = q + 1) {
            depth = depth + (*q == '(') - (*q == ')');
            args[k] = *q;
            k = k + 1;
            if (depth == 0) {
                break;
            }
        }
        args[k] = 0;
        for (i = 0; i < s->local_count; i = i + 1) {
            char assign[32];
            snprintf(assign, sizeof assign, "Assign(%d,", s->locals[i].slot);
            if (in_scope(s, i) && mentions(args, s->locals[i].name) && strstr(stmt, assign) != NULL) {
                return 1;
            }
        }
    }
    return 0;
}

/* facts_list
 *
 *   static void facts_list(const Slice *s, Buf *b, const char *body, const char *inv, const char *measure, int what);
 *
 * Appends what a loop's check is proved with. The prover refuses a fact a step closes without, so it is only what the loop needs: the slice's
 * rule for each kind of statement its body has, update where it assigns, arith with fit and undefined_word where it computes, index_grid
 * where it reads an array, a count's next step where its invariant counts up to a local it assigns, and the labels its clauses use.
 *
 * Parameters
 *   s       - the translation
 *   b       - receives the list, after a ", " if it is not empty
 *   body    - the loop's body as the slice's stmt
 *   inv     - its invariants
 *   measure - its decreases expression, or ""
 *   what    - FACTS_RULES or FACTS_COND, FACTS_VALUES, FACTS_LABELS and FACTS_TESTED, or'd
 *
 * Return value
 *   None.
 */
static void facts_list(const Slice *s, Buf *b, const char *body, const char *inv, const char *measure, int what)
{
    Buf l = {NULL, 0, 0};
    const char *p;
    buf_add(&l, "");
    if (what & (FACTS_RULES | FACTS_COND)) {
        if (strstr(body, "Seq(") != NULL) {
            buf_add(&l, ", runs_seq");
        }
        if (strstr(body, "Assign(") != NULL) {
            buf_add(&l, ", runs_assign");
        }
        if (strstr(body, "If(") != NULL) {
            buf_add(&l, (what & FACTS_COND) ? ", runs_if_cond" : ", runs_if");
        }
        if (strstr(body, "Skip") != NULL) {
            buf_add(&l, ", runs_skip");
        }
        if (strstr(body, "Call(") != NULL) {
            buf_add(&l, ", runs_call");
        }
    }
    if (what & FACTS_VALUES) {
        if (strstr(body, "Assign(") != NULL || strstr(body, "Call(") != NULL) {
            buf_add(&l, ", update");
        }
        if (strstr(body, "Bin(") != NULL) {
            buf_add(&l, ", arith, fit, undefined_word");
        }
        if (s->arrays && strstr(body, "Index(") != NULL) {
            buf_add(&l, ", index_grid");
        }
        if (s->arrays && counts_step(s, inv, body, "row_nonzero")) {
            buf_add(&l, ", row_nonzero_next");
        }
        if (s->arrays && counts_step(s, inv, body, "grid_nonzero")) {
            buf_add(&l, ", grid_nonzero_next");
        }
    }
    if (what & (FACTS_LABELS | FACTS_TESTED)) {
        int k = 0;
        for (p = label_facts.p != NULL ? label_facts.p : ""; *p != 0; k = k + 1) {
            char name[256];
            char number[32];
            size_t n = 0;
            while (*p == ',' || *p == ' ') {
                p = p + 1;
            }
            while (*p != 0 && *p != ',' && n + 1 < sizeof name) {
                name[n] = *p;
                n = n + 1;
                p = p + 1;
            }
            name[n] = 0;
            snprintf(number, sizeof number, "Const(%llu)", k < label_count ? label_values[k] : 0ULL);
            if (n > 0 && (((what & FACTS_LABELS) && (mentions(inv, name) || mentions(measure, name))) ||
                          ((what & FACTS_TESTED) && k < label_count && strstr(body, number) != NULL))) {
                buf_printf(&l, ", %s", name);
            }
        }
    }
    if (l.len > 0) {
        buf_add(b, b->len > 0 ? l.p : l.p + 2);
    }
    free(l.p);
}

/* The pieces of a loop with a loop inside: its body is Seq(pre, Seq(While(test, body), post)), with the inner loop's number. */
typedef struct {
    Buf pre;
    Buf post;
    int inner;
    Buf inner_inv; /* the inner loop's invariants */
} Nest;

/* loop_clauses
 *
 *   static const Clause *loop_clauses(const Node *loop, const Node *body, const Clause **measure, Buf *inv);
 *
 * Finds a loop's invariant and decreases clauses: those between its condition and its body.
 *
 * Parameters
 *   loop    - the N_WHILE or N_FOR
 *   body    - its block
 *   measure - receives its decreases clause, or NULL
 *   inv     - receives its invariants, each in brackets, joined with and; or NULL not to
 *
 * Return value
 *   Its first clause, or NULL if it has none.
 *
 * Errors
 *   A compile error for two decreases clauses.
 */
static const Clause *loop_clauses(const Node *loop, const Node *body, const Clause **measure, Buf *inv)
{
    const Clause *first = NULL;
    int i;
    *measure = NULL;
    for (i = 0; i < clause_count; i = i + 1) {
        Clause *c = &clauses[i];
        if (strcmp(c->file, loop->file) != 0 || c->line <= loop->line || c->line > body->line) {
            continue;
        }
        if (first == NULL) {
            first = c;
        }
        if (c->decreases) {
            if (*measure != NULL) {
                mf_error(c->file, c->line, c->col, "a loop has one decreases", NULL);
            }
            *measure = c;
        } else if (inv != NULL) {
            buf_add(inv, inv->len > 0 ? " and (" : "(");
            buf_add(inv, c->text);
            buf_add(inv, ")");
        }
    }
    return first;
}

/* nest_start
 *
 *   static void nest_start(const Slice *s, const Nest *nest, int number, const char *test, const char *inv, Buf *b);
 *
 * Writes the facts that show a loop's inner loop's invariant where it starts: from the outer invariant and test, through the assignments
 * before it. A count the inner invariant has and the outer one has not starts at its zero, and a label is needed where the outer test
 * compares with its number.
 *
 * Parameters
 *   s      - the translation
 *   nest   - the outer loop's pieces
 *   number - the outer loop's number
 *   test   - its test, as the slice's cond
 *   inv    - its invariants
 *   b      - receives the facts
 *
 * Return value
 *   None.
 */
static void nest_start(const Slice *s, const Nest *nest, int number, const char *test, const char *inv, Buf *b)
{
    buf_printf(b, "%s_while%d_invariant, %s_while%d_test, %s_while%d_invariant, test, eval", s->func, number, s->func, number, s->func,
               nest->inner);
    facts_list(s, b, nest->pre.p, "", "", FACTS_RULES | FACTS_VALUES);
    if (s->arrays && mentions(nest->inner_inv.p, "row_nonzero") && !mentions(inv, "row_nonzero")) {
        buf_add(b, ", row_nonzero_zero");
    }
    if (s->arrays && mentions(nest->inner_inv.p, "grid_nonzero") && !mentions(inv, "grid_nonzero")) {
        buf_add(b, ", grid_nonzero_zero");
    }
    facts_list(s, b, test, "", "", FACTS_TESTED);
}

/* nest_end
 *
 *   static void nest_end(const Slice *s, const Nest *nest, int number, const char *inv, const char *measure, Buf *b);
 *
 * Writes the facts that show a loop's invariant after a turn, from where its inner loop ends, through the assignments after it. Where the
 * outer invariant counts up to a local those assign, the count takes its next step, and int_le_antisym puts the inner loop's local at its
 * bound.
 *
 * Parameters
 *   s       - the translation
 *   nest    - the outer loop's pieces
 *   number  - the outer loop's number
 *   inv     - its invariants
 *   measure - its decreases expression, for a proof that it goes down, or NULL
 *   b       - receives the facts
 *
 * Return value
 *   None.
 */
static void nest_end(const Slice *s, const Nest *nest, int number, const char *inv, const char *measure, Buf *b)
{
    buf_printf(b, "%s_while%d_invariant, ", s->func, number);
    if (measure != NULL) {
        buf_printf(b, "%s_while%d_measure, ", s->func, number);
    }
    buf_printf(b, "%s_while%d_invariant, %s_while%d_test, test, eval", s->func, nest->inner, s->func, nest->inner);
    facts_list(s, b, nest->post.p, inv, measure != NULL ? measure : "", FACTS_RULES | FACTS_VALUES | FACTS_LABELS);
    if (s->arrays && (counts_step(s, inv, nest->post.p, "row_nonzero") || counts_step(s, inv, nest->post.p, "grid_nonzero"))) {
        buf_add(b, ", int_le_antisym");
    }
}

/* loop_checks
 *
 *   static void loop_checks(Slice *s, const Node *loop, const Node *body, const Node *update, const char *test_text, const char *body_text,
 *                           int number, const Nest *nest);
 *
 * Writes what a loop's invariant and decreases clauses mean, and their checks, for the line of its first clause. f_whileN_invariant(start, e) is
 * the invariants, of the locals' values in e, and each local in scope that the loop never assigns still as it was in start, where the loop
 * started. f_whileN_measure(e) is the decreases expression. Then theorems the prover proves with no proof written: f_whileN_keeps, a turn of the
 * body keeps the invariant; with a measure, f_whileN_bounded and f_whileN_turn_ends, a turn ends and takes the measure down, and the measure is
 * not below 0; and from those, by the slice's rules, f_whileN_result, where the loop ends the invariant holds and the test is false, and
 * f_whileN_terminates, the loop ends. A proof about the function uses the last two.
 *
 * A loop with a loop inside has its checks on the line of the } that ends its body, after the inner loop's, which they use: a turn runs the
 * assignments before the inner loop, then the inner loop, whose _result, or _terminates, says where it ends, then the assignments after it.
 *
 * Parameters
 *   s      - the translation, with the locals in scope at the loop
 *   loop   - the N_WHILE or N_FOR
 *   body   - its block
 *   update    - a for loop's update, or NULL
 *   test_text - the test as the slice's cond, as f_whileN_test returns it
 *   body_text - the body as the slice's stmt, as f_whileN_body returns it
 *   number    - the loop's number in its function
 *   nest      - the pieces of its body, for a loop with a loop inside, or NULL
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error for an inner loop with no invariant, or with no decreases inside a loop that has one.
 */
static void loop_checks(Slice *s, const Node *loop, const Node *body, const Node *update, const char *test_text, const char *body_text,
                        int number, const Nest *nest)
{
    Buf inv = {NULL, 0, 0};
    Buf names = {NULL, 0, 0};
    Buf facts = {NULL, 0, 0};
    Buf out = {NULL, 0, 0};
    Buf b2 = {NULL, 0, 0};
    const Clause *measure = NULL;
    const Clause *first;
    const char *f = s->func;
    const char *m;
    int all = FACTS_VALUES | FACTS_LABELS;
    int i;
    buf_add(&inv, "");
    first = loop_clauses(loop, body, &measure, &inv);
    m = measure != NULL ? measure->text : "";
    if (first == NULL || s->at_count == MAX_LOOP_CHECKS || number >= MAX_LOOPS) {
        free(inv.p);
        return;
    }
    if (nest != NULL && !s->loop_inv[nest->inner]) {
        mf_error(first->file, first->line, first->col, "a loop inside a loop with an invariant needs an invariant of its own", NULL);
    }
    if (nest != NULL && measure != NULL && !s->loop_measure[nest->inner]) {
        mf_error(first->file, first->line, first->col, "a loop inside a loop with a decreases needs a decreases of its own", NULL);
    }
    s->loop_inv[number] = 1;
    s->loop_measure[number] = measure != NULL;
    buf_add(&names, "");
    buf_add(&facts, "");
    buf_add(&out, "");
    buf_add(&b2, "");
    if (inv.len == 0) {
        buf_add(&inv, "true");
    }
    /* The invariant: the locals it uses, its clauses, and what the loop leaves as it was. */
    buf_printf(&out, "spec bool %s_while%d_invariant(fn(num) -> value start, fn(num) -> value e) { return ", f, number);
    for (i = 0; i < s->local_count; i = i + 1) {
        if (in_scope(s, i) && !assigns(body->a, s->locals[i].name) && !assigns(update, s->locals[i].name)) {
            buf_printf(&out, "start(%d) == e(%d) and ", s->locals[i].slot, s->locals[i].slot);
        }
    }
    bind_locals(s, inv.p, &names, &facts);
    if (names.len > 0) {
        buf_add(&out, "(exists ");
        buf_add(&out, names.p);
        buf_add(&out, " where ");
        buf_add(&out, facts.p);
        buf_add(&out, " and ");
        buf_add(&out, inv.p);
        buf_add(&out, ")");
    } else {
        buf_add(&out, inv.p);
    }
    buf_add(&out, "; } ");
    if (measure != NULL) {
        int opened = 0;
        buf_printf(&out, "spec int %s_while%d_measure(fn(num) -> value e) { return ", f, number);
        for (i = 0; i < s->local_count; i = i + 1) {
            if (in_scope(s, i) && !s->locals[i].array && mentions(measure->text, s->locals[i].name)) {
                buf_printf(&out, "match (e(%d)) { Num(%s) => ", s->locals[i].slot, s->locals[i].name);
                opened = opened + 1;
            }
        }
        buf_add(&out, "(");
        buf_add(&out, measure->text);
        buf_add(&out, ")");
        for (i = 0; i < opened; i = i + 1) {
            buf_add(&out, ", _ => 0 }");
        }
        buf_add(&out, "; } ");
    }
    /* The checks. Each is proved by the prover's methods alone, so an invariant that does not hold, or is not strong enough to
       show itself kept, is refused at its line, with what is left to show. */
    buf_printf(&out, "theorem %s_while%d_keeps(fn(num) -> value start, fn(num) -> value e, fn(num) -> value e') "
                     "requires %s_while%d_invariant(start, e) and test(e, %s_while%d_test) == Some(true) ", f, number, f, number, f, number);
    buf_printf(&out, "requires runs(e, %s_while%d_body, e') ensures %s_while%d_invariant(start, e') ", f, number, f, number);
    if (nest == NULL) {
        buf_printf(&b2, "%s_while%d_invariant, %s_while%d_test, %s_while%d_body, test, eval", f, number, f, number, f, number);
        facts_list(s, &b2, body_text, inv.p, m, FACTS_RULES | all);
        buf_add(&out, "{ by strip, arith(");
        buf_add(&out, b2.p);
        buf_add(&out, "), algebra; } ");
    } else {
        int k = nest->inner;
        Buf start = {NULL, 0, 0};
        nest_start(s, nest, number, test_text, inv.p, &start);
        nest_end(s, nest, number, inv.p, NULL, &b2);
        buf_printf(&out, "{ have exists fn(num) -> value m1, fn(num) -> value m2 where runs(e, %s, m1) and ", nest->pre.p);
        buf_printf(&out, "runs(m1, While(%s_while%d_test, %s_while%d_body), m2) and runs(m2, %s, e') ", f, k, f, k, nest->post.p);
        buf_printf(&out, "by simplify(%s_while%d_body, runs_seq), use; ", f, number);
        buf_printf(&out, "%s_while%d_result(m1, m2) by arith(%s); ", f, k, start.p);
        buf_printf(&out, "by strip, arith(%s), algebra; } ", b2.p);
        free(start.p);
    }
    buf_printf(&out, "theorem %s_while%d_result(fn(num) -> value start, fn(num) -> value e') "
                     "requires %s_while%d_invariant(start, start) ", f, number, f, number);
    buf_printf(&out, "requires runs(start, While(%s_while%d_test, %s_while%d_body), e') ", f, number, f, number);
    buf_printf(&out, "ensures %s_while%d_invariant(start, e') and test(e', %s_while%d_test) == Some(false) ", f, number, f, number);
    buf_printf(&out, "{ while_rule(fn(fn(num) -> value e) => %s_while%d_invariant(start, e), %s_while%d_test, %s_while%d_body, start, e') ",
               f, number, f, number, f, number);
    buf_printf(&out, "by use(%s_while%d_keeps); by simplify; } ", f, number);
    if (measure != NULL) {
        buf_printf(&out, "theorem %s_while%d_bounded(fn(num) -> value start, fn(num) -> value e) requires %s_while%d_invariant(start, e) ",
                   f, number, f, number);
        buf_printf(&out, "ensures 0 <= %s_while%d_measure(e) and (exists bool v where test(e, %s_while%d_test) == Some(v)) ", f, number, f, number);
        free(b2.p);
        b2.p = NULL;
        b2.len = 0;
        b2.cap = 0;
        buf_printf(&b2, "%s_while%d_invariant, %s_while%d_measure, %s_while%d_test, test, eval", f, number, f, number, f, number);
        /* No label: one the invariant and the measure use is the same there, and 0 <= measure follows from the invariant's bounds. */
        buf_printf(&out, "{ by strip, arith(%s); } ", b2.p);
        buf_printf(&out, "theorem %s_while%d_turn_ends(fn(num) -> value start, fn(num) -> value e) "
                         "requires %s_while%d_invariant(start, e) and test(e, %s_while%d_test) == Some(true) ", f, number, f, number, f, number);
        buf_printf(&out, "ensures exists fn(num) -> value e' where runs(e, %s_while%d_body, e') and %s_while%d_invariant(start, e') ", f, number,
                   f, number);
        buf_printf(&out, "and %s_while%d_measure(e') < %s_while%d_measure(e) ", f, number, f, number);
        /* The body's ifs: runs_if_cond turns each into a condition, split_ifs splits on it, and arith goes on in each case. */
        free(b2.p);
        b2.p = NULL;
        b2.len = 0;
        b2.cap = 0;
        buf_printf(&b2, "%s_while%d_invariant, %s_while%d_measure, %s_while%d_test, %s_while%d_body", f, number, f, number, f, number, f, number);
        if (nest != NULL) {
            buf_printf(&b2, ", %s_while%d_invariant, %s_while%d_test", f, nest->inner, f, nest->inner);
        }
        buf_add(&b2, ", test, eval");
        if (nest == NULL && strstr(body_text, "If(") != NULL) {
            /* The rules first, which turn each if into a condition for split_ifs; then the values, in each case. */
            Buf values = {NULL, 0, 0};
            buf_add(&values, "");
            facts_list(s, &b2, body_text, inv.p, m, FACTS_COND | FACTS_LABELS);
            facts_list(s, &values, body_text, inv.p, m, FACTS_VALUES);
            buf_printf(&out, "{ by strip, arith(%s), split_ifs, arith(%s), algebra; } ", b2.p, values.p);
            free(values.p);
        } else if (nest == NULL) {
            facts_list(s, &b2, body_text, inv.p, m, FACTS_COND | all);
            buf_printf(&out, "{ by strip, arith(%s), algebra; } ", b2.p);
        } else {
            int k = nest->inner;
            Buf start = {NULL, 0, 0};
            Buf pre_rules = {NULL, 0, 0};
            buf_add(&pre_rules, "");
            facts_list(s, &pre_rules, nest->pre.p, "", "", FACTS_RULES);
            nest_start(s, nest, number, test_text, inv.p, &start);
            free(b2.p);
            b2.p = NULL;
            b2.len = 0;
            b2.cap = 0;
            nest_end(s, nest, number, inv.p, measure->text, &b2);
            buf_printf(&out, "{ have exists fn(num) -> value m1 where runs(e, %s, m1) by simplify(%s); ", nest->pre.p, pre_rules.p);
            buf_printf(&out, "%s_while%d_terminates(m1) by arith(%s); ", f, k, start.p);
            buf_printf(&out, "have exists fn(num) -> value m2 where runs(e', %s, m2) and %s_while%d_invariant(start, m2) and ", nest->post.p, f,
                       number);
            buf_printf(&out, "%s_while%d_measure(m2) < %s_while%d_measure(e) ", f, number, f, number);
            buf_printf(&out, "by strip, arith(%s), algebra; ", b2.p);
            free(start.p);
            free(pre_rules.p);
            buf_printf(&out, "by with m2, simplify(%s_while%d_body, runs_seq), use; } ", f, number);
        }
        buf_printf(&out, "theorem %s_while%d_terminates(fn(num) -> value start) requires %s_while%d_invariant(start, start) ", f, number, f,
                   number);
        buf_printf(&out, "ensures exists fn(num) -> value e' where runs(start, While(%s_while%d_test, %s_while%d_body), e') ", f, number, f,
                   number);
        buf_printf(&out, "and %s_while%d_invariant(start, e') and test(e', %s_while%d_test) == Some(false) ", f, number, f, number);
        buf_printf(&out, "{ while_terminates(fn(fn(num) -> value e) => %s_while%d_invariant(start, e), "
                         "fn(fn(num) -> value e) => %s_while%d_measure(e), ", f, number, f, number);
        buf_printf(&out, "%s_while%d_test, %s_while%d_body, start) by use(%s_while%d_bounded, %s_while%d_turn_ends); by use; } ", f, number, f,
                   number, f, number, f, number);
    }
    s->at_line[s->at_count] = nest != NULL ? end_line(body) : first->line;
    s->at_text[s->at_count] = out;
    s->at_count = s->at_count + 1;
    free(inv.p);
    free(names.p);
    free(facts.p);
    free(b2.p);
}

/* plain_assignment
 *
 *   static int plain_assignment(const Node *n);
 *
 * Tests whether a statement is a declaration with a value, an assignment, ++ or --, with no call.
 *
 * Parameters
 *   n - the statement
 *
 * Return value
 *   1 if it is, otherwise 0.
 */
static int plain_assignment(const Node *n)
{
    return (n->kind == N_VAR && n->b != NULL && n->b->kind != N_CALL) || (n->kind == N_ASSIGN && n->b->kind != N_CALL) || n->kind == N_STEP;
}

/* join_seq
 *
 *   static void join_seq(char **parts, int count, Buf *out);
 *
 * Writes statements' texts as one stmt: Skip for none, the statement for one, and Seq(a, rest) for more. Frees the texts.
 *
 * Parameters
 *   parts - the texts
 *   count - how many
 *   out   - receives the stmt
 *
 * Return value
 *   None.
 */
static void join_seq(char **parts, int count, Buf *out)
{
    int i;
    if (count == 0) {
        buf_add(out, "Skip");
    }
    for (i = 0; i < count; i = i + 1) {
        buf_add(out, i < count - 1 ? "Seq(" : "");
        buf_add(out, parts[i]);
        buf_add(out, i < count - 1 ? ", " : "");
        free(parts[i]);
    }
    for (i = 0; i < count - 1; i = i + 1) {
        buf_add(out, ")");
    }
}

static int slice_loop(Slice *s, const Node *loop, const Node *cond, const Node *body, const Node *update, Buf *out);

/* slice_nest
 *
 *   static int slice_nest(Slice *s, const Clause *clause, const Node *body, const Node *update, Buf *out, Nest *nest);
 *
 * Writes the body of a loop with an invariant and a loop inside as Seq(pre, Seq(While(f_whileK_test, f_whileK_body), post)): the assignments
 * before the inner loop, a for loop's first statement among them, the inner loop, and the assignments after it, the outer for loop's update
 * among them. So the outer loop's checks can use where the inner loop ends.
 *
 * Parameters
 *   s      - the translation
 *   clause - the outer loop's first clause, for errors
 *   body   - the outer loop's block
 *   update - its update, or NULL
 *   out    - receives the body
 *   nest   - receives the pieces, zeroed before
 *
 * Return value
 *   1, or 0 with the reason recorded.
 *
 * Errors
 *   A compile error for a body with other than one loop among its own statements, and only assignments before and after it.
 */
static int slice_nest(Slice *s, const Clause *clause, const Node *body, const Node *update, Buf *out, Nest *nest)
{
    char *pre[MAX_LOCALS];
    char *post[MAX_LOCALS];
    int pre_count = 0;
    int post_count = 0;
    const Node *inner = NULL;
    const Node *n;
    Buf loop = {NULL, 0, 0};
    int ok = 1;
    int mark;
    for (n = body->a; n != NULL; n = n->next) {
        if (holds_loop(n) && inner == NULL && (n->kind == N_WHILE || n->kind == N_FOR)) {
            inner = n;
        } else if (!plain_assignment(n)) {
            mf_error(clause->file, clause->line, clause->col,
                     "a loop with an invariant can hold one loop, among its own statements, with only assignments before and after it", NULL);
        }
    }
    if (update != NULL && !plain_assignment(update)) {
        mf_error(clause->file, clause->line, clause->col, "a for loop with a loop inside updates with an assignment", NULL);
    }
    buf_add(&nest->pre, "");
    buf_add(&nest->post, "");
    buf_add(&loop, "");
    for (n = body->a; ok && n != inner; n = n->next) {
        Buf b = {NULL, 0, 0};
        buf_add(&b, "");
        ok = slice_stmt(s, n, &b);
        pre[pre_count] = b.p;
        pre_count = pre_count + 1;
    }
    mark = s->local_count;
    if (ok && inner->kind == N_FOR) {
        Buf b = {NULL, 0, 0};
        buf_add(&b, "");
        if (inner->a == NULL || inner->b == NULL) {
            ok = refuse(s, inner, "a for loop has no first statement or no condition");
        } else if (!plain_assignment(inner->a)) {
            mf_error(clause->file, clause->line, clause->col, "a for loop inside a loop with an invariant starts with an assignment", NULL);
        } else {
            ok = slice_stmt(s, inner->a, &b);
        }
        pre[pre_count] = b.p;
        pre_count = pre_count + 1;
        ok = ok && slice_loop(s, inner, inner->b, inner->d, inner->c, &loop);
    } else if (ok) {
        ok = slice_loop(s, inner, inner->a, inner->b, NULL, &loop);
    }
    s->local_count = mark;
    nest->inner = s->last_loop;
    if (inner != NULL) {
        const Clause *inner_measure;
        buf_add(&nest->inner_inv, "");
        loop_clauses(inner, inner->kind == N_FOR ? inner->d : inner->b, &inner_measure, &nest->inner_inv);
    }
    for (n = inner != NULL ? inner->next : NULL; ok && n != NULL; n = n->next) {
        Buf b = {NULL, 0, 0};
        buf_add(&b, "");
        ok = slice_stmt(s, n, &b);
        post[post_count] = b.p;
        post_count = post_count + 1;
    }
    if (ok && update != NULL) {
        Buf b = {NULL, 0, 0};
        buf_add(&b, "");
        ok = slice_stmt(s, update, &b);
        post[post_count] = b.p;
        post_count = post_count + 1;
    }
    join_seq(pre, pre_count, &nest->pre);
    join_seq(post, post_count, &nest->post);
    if (ok) {
        buf_printf(out, "Seq(%s, Seq(", nest->pre.p);
        buf_add(out, loop.p);
        buf_printf(out, ", %s))", nest->post.p);
    }
    free(loop.p);
    return ok;
}

/* slice_loop
 *
 *   static int slice_loop(Slice *s, const Node *loop, const Node *cond, const Node *body, const Node *update, Buf *out);
 *
 * Writes a loop as While(f_whileN_test, f_whileN_body), and its test and body as specs of their own, so that a proof can name them, and what
 * its invariant and decreases clauses say, with their checks: see loop_checks. Loops are numbered in the order they start, so an outer loop's
 * number is below its inner loops'.
 *
 * Parameters
 *   s      - the translation
 *   loop   - the N_WHILE or N_FOR
 *   cond   - the loop's condition
 *   body   - its block
 *   update - a for loop's update, run after the body, or NULL
 *   out    - receives the While
 *
 * Return value
 *   1, or 0 with the reason recorded.
 */
static int slice_loop(Slice *s, const Node *loop, const Node *cond, const Node *body, const Node *update, Buf *out)
{
    Buf test = {NULL, 0, 0};
    Buf block = {NULL, 0, 0};
    Nest nest;
    const Clause *measure;
    const Clause *first = loop_clauses(loop, body, &measure, NULL);
    int nested = first != NULL && has_loop(body->a);
    int number;
    int ok;
    int mark = s->local_count;
    memset(&nest, 0, sizeof nest);
    s->loops = s->loops + 1;
    number = s->loops;
    buf_add(&test, "");
    buf_add(&block, "");
    ok = slice_cond(s, cond, &test, NULL);
    if (ok && nested) {
        ok = slice_nest(s, first, body, update, &block, &nest);
    } else if (ok) {
        ok = slice_stmts(s, body->a, NULL, update, &block);
    }
    s->local_count = mark;
    if (ok) {
        buf_printf(&s->specs, "spec cond %s_while%d_test() { return %s; } ", s->func, number, test.p);
        buf_printf(&s->specs, "spec stmt %s_while%d_body() { return ", s->func, number);
        buf_add(&s->specs, block.p);
        buf_add(&s->specs, "; } ");
        buf_printf(out, "While(%s_while%d_test, %s_while%d_body)", s->func, number, s->func, number);
        loop_checks(s, loop, body, update, test.p, block.p, number, nested ? &nest : NULL);
    }
    s->last_loop = number;
    free(test.p);
    free(block.p);
    free(nest.pre.p);
    free(nest.post.p);
    free(nest.inner_inv.p);
    return ok;
}

/* proofs_clauses
 *
 *   void proofs_clauses(const Node *program);
 *
 * Checks that every invariant and decreases clause proofs_take found is on a loop: between its condition and its body.
 *
 * Parameters
 *   program - the syntax tree, or any statement in it
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error for a clause on no loop.
 */
void proofs_clauses(const Node *program)
{
    const Node *n;
    int i;
    for (n = program; n != NULL; n = n->next) {
        const Node *body = n->kind == N_WHILE ? n->b : n->kind == N_FOR ? n->d : NULL;
        if (body != NULL) {
            for (i = 0; i < clause_count; i = i + 1) {
                if (strcmp(clauses[i].file, n->file) == 0 && clauses[i].line > n->line && clauses[i].line <= body->line) {
                    clauses[i].claimed = 1;
                }
            }
        }
        if (n->kind != N_EXPR) {
            proofs_clauses(n->a);
            proofs_clauses(n->b);
            proofs_clauses(n->c);
            proofs_clauses(n->d);
        }
    }
    if (program != NULL && program->kind == N_PROGRAM) {
        for (i = 0; i < clause_count; i = i + 1) {
            if (!clauses[i].claimed) {
                mf_error(clauses[i].file, clauses[i].line, clauses[i].col,
                         "an invariant or decreases goes between a loop's condition and its body", NULL);
            }
        }
    }
}

/* slice_stmt
 *
 *   static int slice_stmt(Slice *s, const Node *n, Buf *out);
 *
 * Writes one statement as the slice's stmt. A declaration with a value and an assignment to a local are Assign, ++ and -- are Assign of + 1 and
 * - 1, if and while are If and While, a for loop is its first statement then a While, and a block is its statements. A declaration takes the next
 * local's number.
 *
 * Parameters
 *   s   - the translation
 *   n   - the statement
 *   out - receives its text
 *
 * Return value
 *   1, or 0 with the reason recorded.
 */
static int slice_stmt(Slice *s, const Node *n, Buf *out)
{
    int mark = s->local_count;
    int slot;
    int ok;
    switch (n->kind) {
    case N_VAR:
        if (!i64_type(n->a) || n->b == NULL || n->c != NULL || n->flag != 0) {
            return refuse(s, n, "it declares something other than an i64 with a value");
        }
        if (n->b->kind == N_CALL) {
            /* The arguments are read before the new local is in scope: slice_call reads them once its slot is known, which it is first. */
            slot = s->slots;
            ok = slice_call(s, n->b, slot, out);
            return ok && declare(s, n, n->text, 0) == slot;
        }
        buf_add(out, "Assign(");
        {
            Buf value = {NULL, 0, 0};
            buf_add(&value, "");
            ok = slice_exp(s, n->b, &value);
            slot = ok ? declare(s, n, n->text, 0) : -1;
            if (slot >= 0) {
                buf_printf(out, "%d, ", slot);
                buf_add(out, value.p);
                buf_add(out, ")");
            }
            free(value.p);
            return slot >= 0;
        }
    case N_ASSIGN:
        if (n->a->kind != N_NAME || n->c != NULL || n->flag != 0) {
            return refuse(s, n, "it assigns to something other than a local");
        }
        slot = find_local(s, n->a->text);
        if (slot < 0) {
            return refuse(s, n, "it assigns to a name that is not one of its locals");
        }
        if (n->b->kind == N_CALL) {
            return slice_call(s, n->b, slot, out);
        }
        buf_printf(out, "Assign(%d, ", slot);
        if (!slice_exp(s, n->b, out)) {
            return 0;
        }
        buf_add(out, ")");
        return 1;
    case N_STEP:
        if (n->a->kind != N_NAME || (slot = find_local(s, n->a->text)) < 0) {
            return refuse(s, n, "it steps something other than a local");
        }
        buf_printf(out, "Assign(%d, Bin(%s, Var(%d), Const(1)))", slot, n->text[0] == '+' ? "Plus" : "Minus", slot);
        return 1;
    case N_IF:
        /* A != b, a <= b and a >= b are the opposite of a cond: their branches are written the other way round. */
        {
            Buf then = {NULL, 0, 0};
            Buf other = {NULL, 0, 0};
            int negated = 0;
            buf_add(&then, "");
            buf_add(&other, "");
            buf_add(out, "If(");
            ok = slice_cond(s, n->a, out, &negated);
            if (ok) {
                ok = slice_stmts(s, n->b->a, NULL, NULL, &then);
                s->local_count = mark;
            }
            if (ok) {
                if (n->c == NULL) {
                    buf_add(&other, "Skip");
                } else if (n->c->kind == N_IF) {
                    ok = slice_stmt(s, n->c, &other);
                } else {
                    ok = slice_stmts(s, n->c->a, NULL, NULL, &other);
                }
                s->local_count = mark;
            }
            buf_printf(out, ", %s, ", negated ? other.p : then.p);
            buf_add(out, negated ? then.p : other.p);
            buf_add(out, ")");
            free(then.p);
            free(other.p);
            return ok;
        }
    case N_WHILE:
        ok = slice_loop(s, n, n->a, n->b, NULL, out);
        s->local_count = mark;
        return ok;
    case N_FOR:
        if (n->a == NULL || n->b == NULL) {
            return refuse(s, n, "a for loop has no first statement or no condition");
        }
        buf_add(out, "Seq(");
        ok = slice_stmt(s, n->a, out);
        if (ok) {
            buf_add(out, ", ");
            ok = slice_loop(s, n, n->b, n->d, n->c, out);
        }
        buf_add(out, ")");
        s->local_count = mark;
        return ok;
    case N_BLOCK:
        ok = slice_stmts(s, n->a, NULL, NULL, out);
        s->local_count = mark;
        return ok;
    case N_RETURN:
        return refuse(s, n, "it returns before its last statement");
    default:
        return refuse(s, n, "it has a statement other than a declaration, an assignment, ++, --, if, while, for or a block");
    }
}

/* slice_stmts
 *
 *   static int slice_stmts(Slice *s, const Node *first, const Node *stop, const Node *extra, Buf *out);
 *
 * Writes a list of statements as one stmt: Skip for none, the statement for one, and Seq(a, rest) for more.
 *
 * Parameters
 *   s     - the translation
 *   first - the first statement, the rest following by next, or NULL
 *   stop  - the statement to stop before, or NULL for the end of the list
 *   extra - a statement to run after them, a for loop's update, or NULL
 *   out   - receives the text
 *
 * Return value
 *   1, or 0 with the reason recorded.
 */
static int slice_stmts(Slice *s, const Node *first, const Node *stop, const Node *extra, Buf *out)
{
    const Node *n;
    int count = 0;
    int i;
    for (n = first; n != stop; n = n->next) {
        count = count + 1;
    }
    if (extra != NULL) {
        count = count + 1;
    }
    if (count == 0) {
        buf_add(out, "Skip");
        return 1;
    }
    n = first;
    for (i = 0; i < count; i = i + 1) {
        const Node *here = n != stop ? n : extra;
        if (i < count - 1) {
            buf_add(out, "Seq(");
        }
        if (!slice_stmt(s, here, out)) {
            return 0;
        }
        if (i < count - 1) {
            buf_add(out, ", ");
        }
        if (n != stop) {
            n = n->next;
        }
    }
    for (i = 0; i < count - 1; i = i + 1) {
        buf_add(out, ")");
    }
    return 1;
}

/* fp_name_ok
 *
 *   static int fp_name_ok(const char *name);
 *
 * Tests whether a name can be a name in the prover too: letters, digits and _, and not one of its keywords.
 *
 * Parameters
 *   name - the name
 *
 * Return value
 *   1 if it can, otherwise 0.
 */
static int fp_name_ok(const char *name)
{
    size_t i;
    for (i = 0; name[i] != 0; i = i + 1) {
        if (name[i] == '-') {
            return 0;
        }
    }
    for (i = 0; i < sizeof FP_KEYWORDS / sizeof FP_KEYWORDS[0]; i = i + 1) {
        if (strcmp(name, FP_KEYWORDS[i]) == 0) {
            return 0;
        }
    }
    return 1;
}

/* slice_func
 *
 *   static int slice_func(const Node *f, Buf *out, Buf *lines, int count, const char **why, const Node **where);
 *
 * Writes a function as data, if it is inside the slice: specs f_body, the function's statements, and f_result, the expression it returns, and a
 * spec for the test and the body of each loop. Its parameters are locals 0, 1, ... in order, and each declaration takes the next number.
 *
 * Parameters
 *   f     - the N_FUNC
 *   out   - receives the specs, on one line
 *   lines - the output's lines, which receive what each loop's clauses say, on the line of its first clause
 *   count - how many lines there are
 *   why   - receives why it is not in the slice
 *   where - receives the node that is not
 *
 * Return value
 *   1 if it is in the slice, otherwise 0.
 *
 * Example
 *   i64 add(i64 a, i64 b) { i64 c = a + b; ret c; } gives
 *   spec stmt add_body() { return Assign(2, Bin(Plus, Var(0), Var(1))); } spec exp add_result() { return Var(2); }
 */
static int slice_func(const Node *f, Buf *out, Buf *lines, int count, const char **why, const Node **where)
{
    static Slice s;
    Buf body = {NULL, 0, 0};
    Buf result = {NULL, 0, 0};
    const Node *p;
    const Node *last = NULL;
    const Node *n;
    int ok = 1;
    int i;
    memset(&s, 0, sizeof s);
    s.func = f->text;
    buf_add(&s.specs, "");
    buf_add(&body, "");
    buf_add(&result, "");
    if (!fp_name_ok(f->text)) {
        ok = refuse(&s, f, "its name is not a name in the prover");
    }
    if (ok && !plain_i64(f->a)) {
        ok = refuse(&s, f, "it does not return an i64");
    }
    for (p = f->b; ok && p != NULL; p = p->next) {
        const Type *t = p->type;
        while (t != NULL && t->kind == TY_ARRAY) {
            t = t->elem;
        }
        if (p->flag == PASS_READ && p->type != NULL && p->type->kind == TY_ARRAY && t != NULL && t->kind == TY_U8) {
            /* A read-only array of u8: one local, holding Arr of its rows, or of its elements. */
            s.arrays = 1;
            ok = declare(&s, p, p->text, 1) >= 0;
        } else if (!i64_type(p->a) || p->flag != PASS_VALUE) {
            ok = refuse(&s, p, "a parameter is not an i64 passed by value or a read array of u8");
        } else {
            ok = declare(&s, p, p->text, 0) >= 0;
        }
    }
    for (n = f->c->a; n != NULL; n = n->next) {
        last = n;
    }
    if (ok && (last == NULL || last->kind != N_RETURN || last->a == NULL)) {
        ok = refuse(&s, f, "its last statement is not a ret of a value");
    }
    /* Every statement but the ret, then the ret's value, read with the locals declared at the top level still in scope. */
    ok = ok && slice_stmts(&s, f->c->a, last, NULL, &body) && slice_exp(&s, last->a, &result);
    if (ok) {
        buf_add(out, s.specs.p);
        buf_printf(out, "spec stmt %s_body() { return ", f->text);
        buf_add(out, body.p);
        buf_printf(out, "; } spec exp %s_result() { return ", f->text);
        buf_add(out, result.p);
        buf_add(out, "; }");
        if (sliced_count < MAX_SLICED) {
            sliced[sliced_count] = f->text;
            sliced_count = sliced_count + 1;
        }
        for (i = 0; i < s.at_count; i = i + 1) {
            if (s.at_line[i] >= 1 && s.at_line[i] <= count) {
                buf_add(&lines[s.at_line[i] - 1], s.at_text[i].p);
            }
        }
    } else {
        *why = s.why;
        *where = s.where;
    }
    for (i = 0; i < s.at_count; i = i + 1) {
        free(s.at_text[i].p);
    }
    free(s.specs.p);
    free(body.p);
    free(result.p);
    return ok;
}

/* label_value
 *
 *   static int label_value(const char *line, char *name, size_t room, unsigned long long *value);
 *
 * Reads a label whose value is a number alone, as in @W (16).
 *
 * Parameters
 *   line  - a line of the source
 *   name  - receives the label's name
 *   room  - the size of name
 *   value - receives the number
 *
 * Return value
 *   1 for such a label, otherwise 0.
 */
static int label_value(const char *line, char *name, size_t room, unsigned long long *value)
{
    const char *p = line;
    size_t n = 0;
    char *end;
    while (*p == ' ' || *p == '\t') {
        p = p + 1;
    }
    if (*p != '@') {
        return 0;
    }
    p = p + 1;
    while ((p[n] >= 'a' && p[n] <= 'z') || (p[n] >= 'A' && p[n] <= 'Z') || (p[n] >= '0' && p[n] <= '9') || p[n] == '_' || p[n] == '-') {
        n = n + 1;
    }
    if (n == 0 || n >= room || p[0] < 'A' || (p[0] >= '0' && p[0] <= '9')) {
        return 0;
    }
    memcpy(name, p, n);
    name[n] = 0;
    p = p + n;
    while (*p == ' ' || *p == '\t') {
        p = p + 1;
    }
    if (*p != '(') {
        return 0;
    }
    p = p + 1;
    while (*p == ' ' || *p == '\t') {
        p = p + 1;
    }
    if (*p < '0' || *p > '9') {
        return 0;
    }
    *value = strtoull(p, &end, 10);
    p = end;
    while (*p == ' ' || *p == '\t') {
        p = p + 1;
    }
    if (*p != ')') {
        return 0;
    }
    p = p + 1;
    while (*p == ' ' || *p == '\t' || *p == '\r') {
        p = p + 1;
    }
    return *p == '\n' || *p == 0 || (p[0] == '/' && p[1] == '/');
}

/* proofs_write
 *
 *   void proofs_write(const char *file, const char *items, const char *src, const Node *program, FILE *to);
 *
 * Writes the file for the prover: the items proofs_take found, each on its own lines, and, on the otherwise empty lines of the program, a spec for
 * each label whose value is a number, spec num W() { return 16; }, and the specs of each function inside the slice. Line 1 starts with
 * import slice, sliceRules;. So line n of the result is line n of the source, and an error the prover reports there is about that line. Each
 * function left out is named on stderr, with why.
 *
 * Parameters
 *   file    - the source file's name; only its functions are written
 *   items   - what proofs_take returned for it
 *   src     - its text, after proofs_take
 *   program - the checked syntax tree
 *   to      - where to write
 *
 * Return value
 *   None.
 */
void proofs_write(const char *file, const char *items, const char *src, const Node *program, FILE *to)
{
    static char name[256];
    Buf *lines;
    int count = 1;
    int line;
    const char *p;
    const Node *f;
    for (p = items; *p != 0; p = p + 1) {
        if (*p == '\n') {
            count = count + 1;
        }
    }
    lines = calloc((size_t)count + 1, sizeof(Buf));
    if (lines == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    for (line = 0; line < count; line = line + 1) {
        buf_add(&lines[line], "");
    }
    buf_add(&lines[0], "import slice, sliceRules; ");
    source_text = src;
    /* Labels, on their own lines, which hold no item. */
    line = 0;
    for (p = src; *p != 0; line = line + 1) {
        unsigned long long value;
        if (label_value(p, name, sizeof name, &value)) {
            if (fp_name_ok(name)) {
                buf_printf(&lines[line], "spec num %s() { return %llu; } ", name, value);
                buf_printf(&label_facts, ", %s", name);
                if (label_count < MAX_LABELS) {
                    label_values[label_count] = value;
                    label_count = label_count + 1;
                }
            } else {
                fprintf(stderr, "%s:%d: note: the label %s is not a name in the prover, so proofs cannot use it\n", file, line + 1, name);
            }
        }
        while (*p != 0 && *p != '\n') {
            p = p + 1;
        }
        if (*p == '\n') {
            p = p + 1;
        }
    }
    for (f = program->a; f != NULL; f = f->next) {
        const char *why = NULL;
        const Node *where = NULL;
        Buf specs = {NULL, 0, 0};
        if (f->kind != N_FUNC || strcmp(f->file, file) != 0) {
            continue;
        }
        buf_add(&specs, "");
        if (slice_func(f, &specs, lines, count, &why, &where)) {
            if (f->line >= 1 && f->line <= count) {
                buf_add(&lines[f->line - 1], specs.p);
                buf_add(&lines[f->line - 1], " ");
            }
        } else {
            fprintf(stderr, "%s:%d: note: %s is not in the proofs' slice: %s\n", file, where != NULL ? where->line : f->line, f->text, why);
        }
        free(specs.p);
    }
    /* Then the items, after what was put on their lines. */
    line = 0;
    for (p = items; ; p = p + 1) {
        if (*p == '\n' || *p == 0) {
            size_t n = lines[line].len;
            while (n > 0 && lines[line].p[n - 1] == ' ') {
                n = n - 1;
            }
            fprintf(to, "%.*s\n", (int)n, lines[line].p);
            free(lines[line].p);
            line = line + 1;
            if (*p == 0) {
                break;
            }
        } else {
            char c[2];
            c[0] = *p;
            c[1] = 0;
            buf_add(&lines[line], c);
        }
    }
    free(lines);
}
