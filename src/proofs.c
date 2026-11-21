/* Proofs in a program: spec, theorem and example items, taken out before lexing and written, with the program's labels and its functions
   inside the slice, to a file for nanoFahr's prover. See docs/prover.md. */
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

/* ", W, H" for the labels written as specs, so that the loops' checks can use what they are. */
static Buf label_facts;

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
 *   format - a printf format, whose result is under 512 bytes
 *
 * Return value
 *   None.
 */
static void buf_printf(Buf *b, const char *format, ...)
{
    static char tmp[512];
    va_list ap;
    va_start(ap, format);
    vsnprintf(tmp, sizeof tmp, format, ap);
    va_end(ap);
    buf_add(b, tmp);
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
} Local;

typedef struct {
    const char *func;
    Local locals[MAX_LOCALS];
    int local_count;
    int slots;
    int loops;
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

/* find_local
 *
 *   static int find_local(const Slice *s, const char *name);
 *
 * Finds the slot of the innermost local with a name.
 *
 * Parameters
 *   s    - the translation
 *   name - the name
 *
 * Return value
 *   The slot, or -1 if no local has the name.
 */
static int find_local(const Slice *s, const char *name)
{
    int i;
    for (i = s->local_count - 1; i >= 0; i = i - 1) {
        if (strcmp(s->locals[i].name, name) == 0) {
            return s->locals[i].slot;
        }
    }
    return -1;
}

/* declare
 *
 *   static int declare(Slice *s, const Node *n, const char *name);
 *
 * Gives a new local the next slot. Every declaration has its own, so a local that goes out of scope never shares one with a later local.
 *
 * Parameters
 *   s    - the translation
 *   n    - the declaration, for the reason if there are too many
 *   name - the local's name
 *
 * Return value
 *   Its slot, or -1 with the reason recorded.
 */
static int declare(Slice *s, const Node *n, const char *name)
{
    if (s->local_count == MAX_LOCALS) {
        refuse(s, n, "it has too many locals");
        return -1;
    }
    s->locals[s->local_count].name = name;
    s->locals[s->local_count].slot = s->slots;
    s->local_count = s->local_count + 1;
    s->slots = s->slots + 1;
    return s->slots - 1;
}

/* slice_exp
 *
 *   static int slice_exp(Slice *s, const Node *e, Buf *out);
 *
 * Writes an expression as the slice's exp: a number, a local, or +, - and * of those.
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
            return refuse(s, e, "it uses a name that is not one of its locals");
        }
        buf_printf(out, "Var(%d)", slot);
        return 1;
    }
    if (e->kind == N_BINARY && (strcmp(e->text, "+") == 0 || strcmp(e->text, "-") == 0 || strcmp(e->text, "*") == 0)) {
        const char *op = e->text[0] == '+' ? "Plus" : e->text[0] == '-' ? "Minus" : "Times";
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
    return refuse(s, e, "it computes something other than +, - and * of numbers and locals");
}

/* slice_cond
 *
 *   static int slice_cond(Slice *s, const Node *e, Buf *out);
 *
 * Writes a condition as the slice's cond: a < b, a > b, which is b < a, or a == b.
 *
 * Parameters
 *   s   - the translation
 *   e   - the condition
 *   out - receives its text
 *
 * Return value
 *   1, or 0 with the reason recorded.
 */
static int slice_cond(Slice *s, const Node *e, Buf *out)
{
    const Node *l;
    const Node *r;
    if (e->kind != N_BINARY || !(strcmp(e->text, "<") == 0 || strcmp(e->text, ">") == 0 || strcmp(e->text, "==") == 0)) {
        return refuse(s, e, "it tests something other than <, > or ==");
    }
    l = e->text[0] == '>' ? e->b : e->a;
    r = e->text[0] == '>' ? e->a : e->b;
    buf_add(out, e->text[0] == '=' ? "Same(" : "Less(");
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

static int slice_stmts(Slice *s, const Node *first, const Node *stop, const Node *extra, Buf *out);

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
        if (n->kind == N_WHILE || n->kind == N_FOR) {
            return 1;
        }
        if (has_loop(n->a) || has_loop(n->b) || has_loop(n->c) || has_loop(n->d)) {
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
 * Gives a clause's names their values: for each local in scope that the clause uses, int NAME for an exists, and e(SLOT) == Num(NAME).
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
            buf_printf(names, "%sint %s", names->len > 0 ? ", " : "", s->locals[i].name);
            buf_printf(facts, "%se(%d) == Num(%s)", facts->len > 0 ? " and " : "", s->locals[i].slot, s->locals[i].name);
        }
    }
}

/* run_rules
 *
 *   static void run_rules(Buf *out, const char *body, const char *if_rule);
 *
 * Appends the slice's rule for each kind of statement a loop's body has, each after a comma.
 *
 * Parameters
 *   out     - receives , runs_seq, runs_assign and the rest
 *   body    - the body as the slice's stmt
 *   if_rule - the rule for an If: runs_if, or runs_if_cond to split on its condition
 *
 * Return value
 *   None.
 */
static void run_rules(Buf *out, const char *body, const char *if_rule)
{
    if (strstr(body, "Seq(") != NULL) {
        buf_add(out, ", runs_seq");
    }
    if (strstr(body, "Assign(") != NULL) {
        buf_add(out, ", runs_assign");
    }
    if (strstr(body, "If(") != NULL) {
        buf_printf(out, ", %s", if_rule);
    }
    if (strstr(body, "Skip") != NULL) {
        buf_add(out, ", runs_skip");
    }
}

/* value_facts
 *
 *   static void value_facts(Buf *out, const char *body);
 *
 * Appends the facts about the values a loop's body leaves, each after a comma: update where it assigns, and arith with what it rests on, fit
 * and undefined_word, where it computes.
 *
 * Parameters
 *   out  - receives , update, arith, fit, undefined_word, or less
 *   body - the body as the slice's stmt
 *
 * Return value
 *   None.
 */
static void value_facts(Buf *out, const char *body)
{
    if (strstr(body, "Assign(") != NULL) {
        buf_add(out, ", update");
    }
    if (strstr(body, "Bin(") != NULL) {
        buf_add(out, ", arith, fit, undefined_word");
    }
}

/* labels_used
 *
 *   static void labels_used(Buf *out, const char *invariant, const char *measure);
 *
 * Appends each label an invariant or a measure uses, after a comma. A loop's test and body hold no label: the slice has locals and numbers.
 *
 * Parameters
 *   out       - receives , LIMIT, or nothing
 *   invariant - the invariant's clauses
 *   measure   - the decreases expression, or ""
 *
 * Return value
 *   None.
 */
static void labels_used(Buf *out, const char *invariant, const char *measure)
{
    const char *p = label_facts.p != NULL ? label_facts.p : "";
    while (*p != 0) {
        char name[256];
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
        if (n > 0 && (mentions(invariant, name) || mentions(measure, name))) {
            buf_printf(out, ", %s", name);
        }
    }
}

/* loop_checks
 *
 *   static void loop_checks(Slice *s, const Node *loop, const Node *body, const Node *update, const char *body_text, int number);
 *
 * Writes what a loop's invariant and decreases clauses mean, and their checks, for the line of its first clause. f_whileN_invariant(start, e) is
 * the invariants, of the locals' values in e, and each local in scope that the loop never assigns still as it was in start, where the loop
 * started. f_whileN_measure(e) is the decreases expression. Then theorems the prover proves with no proof written: f_whileN_keeps, a turn of the
 * body keeps the invariant; with a measure, f_whileN_bounded and f_whileN_turn_ends, a turn ends and takes the measure down, and the measure is
 * not below 0; and from those, by the slice's rules, f_whileN_result, where the loop ends the invariant holds and the test is false, and
 * f_whileN_terminates, the loop ends. A proof about the function uses the last two.
 *
 * Parameters
 *   s      - the translation, with the locals in scope at the loop
 *   loop   - the N_WHILE or N_FOR
 *   body   - its block
 *   update    - a for loop's update, or NULL
 *   body_text - the body as the slice's stmt, as f_whileN_body returns it
 *   number    - the loop's number in its function
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error for two decreases clauses, and for clauses on a loop with a loop inside, which are not checked yet.
 */
static void loop_checks(Slice *s, const Node *loop, const Node *body, const Node *update, const char *body_text, int number)
{
    Buf inv = {NULL, 0, 0};
    Buf names = {NULL, 0, 0};
    Buf facts = {NULL, 0, 0};
    Buf out = {NULL, 0, 0};
    Buf b2 = {NULL, 0, 0};
    const Clause *measure = NULL;
    const Clause *first = NULL;
    Buf rules = {NULL, 0, 0};
    Buf labels = {NULL, 0, 0};
    const char *f = s->func;
    int i;
    for (i = 0; i < clause_count; i = i + 1) {
        Clause *c = &clauses[i];
        if (strcmp(c->file, loop->file) != 0 || c->line <= loop->line || c->line > body->line) {
            continue;
        }
        if (first == NULL) {
            first = c;
        }
        if (has_loop(body->a)) {
            mf_error(c->file, c->line, c->col, "an invariant on a loop with a loop inside it is not checked yet", NULL);
        }
        if (c->decreases) {
            if (measure != NULL) {
                mf_error(c->file, c->line, c->col, "a loop has one decreases", NULL);
            }
            measure = c;
        } else {
            buf_add(&inv, inv.len > 0 ? " and (" : "(");
            buf_add(&inv, c->text);
            buf_add(&inv, ")");
        }
    }
    if (first == NULL || s->at_count == MAX_LOOP_CHECKS) {
        return;
    }
    buf_add(&inv, "");
    buf_add(&names, "");
    buf_add(&facts, "");
    buf_add(&out, "");
    buf_add(&rules, "");
    buf_add(&labels, "");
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
            if (in_scope(s, i) && mentions(measure->text, s->locals[i].name)) {
                buf_printf(&out, "match (e(%d)) { Num(%s) => ", s->locals[i].slot, s->locals[i].name);
                opened = opened + 1;
            }
        }
        buf_add(&out, "(");
        buf_add(&out, measure->text);
        buf_add(&out, ")");
        for (i = 0; i < opened; i = i + 1) {
            buf_add(&out, ", Undefined => 0 }");
        }
        buf_add(&out, "; } ");
    }
    /* The checks. Each is proved by the prover's methods alone, so an invariant that does not hold, or is not strong enough to
       show itself kept, is refused at its line, with what is left to show. The prover refuses a fact a step closes without, so each
       by names only the facts its loop needs: the rules of the statements its body has, the arithmetic's only if it computes, and
       the labels the clauses use, which a turn of the body needs where the invariant bounds what it computes by one. */
    labels_used(&labels, inv.p, measure != NULL ? measure->text : "");
    run_rules(&rules, body_text, "runs_if");
    value_facts(&rules, body_text);
    buf_printf(&out, "theorem %s_while%d_keeps(fn(num) -> value start, fn(num) -> value e, fn(num) -> value e') "
                     "requires %s_while%d_invariant(start, e) and test(e, %s_while%d_test) == Some(true) ", f, number, f, number, f, number);
    buf_printf(&out, "requires runs(e, %s_while%d_body, e') ensures %s_while%d_invariant(start, e') ", f, number, f, number);
    buf_printf(&out, "{ by strip, arith(%s_while%d_invariant, %s_while%d_test, %s_while%d_body, test, eval", f, number, f, number, f, number);
    buf_add(&out, rules.p);
    buf_add(&out, labels.p);
    buf_add(&out, "), algebra; } ");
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
        buf_printf(&out, "{ by strip, arith(%s_while%d_invariant, %s_while%d_measure, %s_while%d_test, test, eval", f, number, f, number, f,
                   number);
        /* The measure's labels only: one the invariant uses is carried as it is, and 0 <= measure follows from the invariant's bounds. */
        labels_used(&b2, "", measure->text);
        buf_add(&out, b2.p);
        free(b2.p);
        b2.p = NULL;
        b2.len = 0;
        b2.cap = 0;
        buf_add(&b2, "");
        buf_add(&out, "); } ");
        buf_printf(&out, "theorem %s_while%d_turn_ends(fn(num) -> value start, fn(num) -> value e) "
                         "requires %s_while%d_invariant(start, e) and test(e, %s_while%d_test) == Some(true) ", f, number, f, number, f, number);
        buf_printf(&out, "ensures exists fn(num) -> value e' where runs(e, %s_while%d_body, e') and %s_while%d_invariant(start, e') ", f, number,
                   f, number);
        buf_printf(&out, "and %s_while%d_measure(e') < %s_while%d_measure(e) ", f, number, f, number);
        /* The body's ifs: runs_if_cond turns each into a condition, with the run's other rules, and split_ifs splits on it; then update
           and the arithmetic finish each case. Without an if, one arith does all of it. */
        free(rules.p);
        rules.p = NULL;
        rules.len = 0;
        rules.cap = 0;
        buf_add(&rules, "");
        run_rules(&rules, body_text, "runs_if_cond");
        buf_printf(&out, "{ by strip, arith(%s_while%d_invariant, %s_while%d_measure, %s_while%d_test, %s_while%d_body, test, eval", f, number,
                   f, number, f, number, f, number);
        buf_add(&out, rules.p);
        value_facts(&b2, body_text);
        if (strstr(body_text, "If(") != NULL && b2.len > 0) {
            buf_add(&out, labels.p);
            buf_add(&out, "), split_ifs, arith(");
            buf_add(&out, b2.p + 2);
        } else {
            buf_add(&out, b2.p);
            buf_add(&out, labels.p);
        }
        buf_add(&out, "), algebra; } ");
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
    s->at_line[s->at_count] = first->line;
    s->at_text[s->at_count] = out;
    s->at_count = s->at_count + 1;
    free(inv.p);
    free(names.p);
    free(facts.p);
    free(b2.p);
    free(rules.p);
    free(labels.p);
}

/* slice_loop
 *
 *   static int slice_loop(Slice *s, const Node *loop, const Node *cond, const Node *body, const Node *update, Buf *out);
 *
 * Writes a loop as While(f_whileN_test, f_whileN_body), and its test and body as specs of their own, so that a proof can name them, and what
 * its invariant and decreases clauses say, with their checks: see loop_checks.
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
    int number;
    int ok;
    int mark = s->local_count;
    buf_add(&test, "");
    buf_add(&block, "");
    ok = slice_cond(s, cond, &test) && slice_stmts(s, body->a, NULL, update, &block);
    s->local_count = mark;
    if (ok) {
        s->loops = s->loops + 1;
        number = s->loops;
        buf_printf(&s->specs, "spec cond %s_while%d_test() { return %s; } ", s->func, number, test.p);
        buf_printf(&s->specs, "spec stmt %s_while%d_body() { return ", s->func, number);
        buf_add(&s->specs, block.p);
        buf_add(&s->specs, "; } ");
        buf_printf(out, "While(%s_while%d_test, %s_while%d_body)", s->func, number, s->func, number);
        loop_checks(s, loop, body, update, block.p, number);
    }
    free(test.p);
    free(block.p);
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
        buf_add(out, "Assign(");
        {
            Buf value = {NULL, 0, 0};
            buf_add(&value, "");
            ok = slice_exp(s, n->b, &value);
            slot = ok ? declare(s, n, n->text) : -1;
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
        buf_add(out, "If(");
        ok = slice_cond(s, n->a, out);
        if (ok) {
            buf_add(out, ", ");
            ok = slice_stmts(s, n->b->a, NULL, NULL, out);
            s->local_count = mark;
        }
        if (ok) {
            buf_add(out, ", ");
            if (n->c == NULL) {
                buf_add(out, "Skip");
            } else if (n->c->kind == N_IF) {
                ok = slice_stmt(s, n->c, out);
            } else {
                ok = slice_stmts(s, n->c->a, NULL, NULL, out);
            }
            s->local_count = mark;
        }
        buf_add(out, ")");
        return ok;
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
        if (!i64_type(p->a) || p->flag != PASS_VALUE) {
            ok = refuse(&s, p, "a parameter is not an i64 passed by value");
        } else {
            ok = declare(&s, p, p->text) >= 0;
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
    /* Labels, on their own lines, which hold no item. */
    line = 0;
    for (p = src; *p != 0; line = line + 1) {
        unsigned long long value;
        if (label_value(p, name, sizeof name, &value)) {
            if (fp_name_ok(name)) {
                buf_printf(&lines[line], "spec num %s() { return %llu; } ", name, value);
                buf_printf(&label_facts, ", %s", name);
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
