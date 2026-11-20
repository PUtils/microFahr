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

/* slice_loop
 *
 *   static int slice_loop(Slice *s, const Node *cond, const Node *body, const Node *update, Buf *out);
 *
 * Writes a loop as While(f_whileN_test, f_whileN_body), and its test and body as specs of their own, so that a proof can name them.
 *
 * Parameters
 *   s      - the translation
 *   cond   - the loop's condition
 *   body   - its block
 *   update - a for loop's update, run after the body, or NULL
 *   out    - receives the While
 *
 * Return value
 *   1, or 0 with the reason recorded.
 */
static int slice_loop(Slice *s, const Node *cond, const Node *body, const Node *update, Buf *out)
{
    Buf test = {NULL, 0, 0};
    Buf block = {NULL, 0, 0};
    int number;
    int ok;
    buf_add(&test, "");
    buf_add(&block, "");
    ok = slice_cond(s, cond, &test) && slice_stmts(s, body->a, NULL, update, &block);
    if (ok) {
        s->loops = s->loops + 1;
        number = s->loops;
        buf_printf(&s->specs, "spec cond %s_while%d_test() { return %s; } ", s->func, number, test.p);
        buf_printf(&s->specs, "spec stmt %s_while%d_body() { return ", s->func, number);
        buf_add(&s->specs, block.p);
        buf_add(&s->specs, "; } ");
        buf_printf(out, "While(%s_while%d_test, %s_while%d_body)", s->func, number, s->func, number);
    }
    free(test.p);
    free(block.p);
    return ok;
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
        ok = slice_loop(s, n->a, n->b, NULL, out);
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
            ok = slice_loop(s, n->b, n->d, n->c, out);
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
 *   static int slice_func(const Node *f, Buf *out, const char **why, const Node **where);
 *
 * Writes a function as data, if it is inside the slice: specs f_body, the function's statements, and f_result, the expression it returns, and a
 * spec for the test and the body of each loop. Its parameters are locals 0, 1, ... in order, and each declaration takes the next number.
 *
 * Parameters
 *   f     - the N_FUNC
 *   out   - receives the specs, on one line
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
static int slice_func(const Node *f, Buf *out, const char **why, const Node **where)
{
    static Slice s;
    Buf body = {NULL, 0, 0};
    Buf result = {NULL, 0, 0};
    const Node *p;
    const Node *last = NULL;
    const Node *n;
    int ok = 1;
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
    } else {
        *why = s.why;
        *where = s.where;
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
        if (slice_func(f, &specs, &why, &where)) {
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
