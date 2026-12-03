/* The type checker. It decides whether a program means anything, and enforces the language's two rules about proof: a
   value used in a condition, an index or a host call has to be proved not to be Undefined, and an array index has to
   be proved in range and a divisor not zero. Proof is tracked through the code, with no marker in the types.

   A proof is only ever made more cautious by what the checker cannot see, so a correct program may need a test
   written out before it compiles. That is the intended trade. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ast.h"

#define MAX_VARS 1024
#define I64_MAX 9223372036854775807LL

/* A local, a parameter or a global, and what is proved about it right now. */
typedef struct {
    const char *name;
    Type *type;
    int proved;         /* not Undefined. Meaningful for signed integers and pointers */
    int has_range;
    int64_t lo;
    int64_t hi;
    const char *below;  /* the value is below this array's length */
    int read_only;
    int is_global;
    int has_value;      /* something has been written to it on every path to here */
} Var;

/* What is known about an expression's value. */
typedef struct {
    Type *type;
    int proved;
    int has_range;
    int64_t lo;
    int64_t hi;
    const char *len_of; /* this is the length of the array with this name */
    const char *below;  /* the value is below this array's length */
    int is_big;         /* a literal above 2^63 - 1, which only fits a u64 */
} Value;

typedef struct {
    Node *program;
    Var vars[MAX_VARS];
    int var_count;
    const Node *function;
    Type *return_type;
    int loop_depth;
    int wrapping;       /* the arithmetic being checked goes to a modulo destination */
} Checker;

static Type *type_of(Checker *c, const Node *n);
static void check_expr(Checker *c, Node *n, Value *out);
static void check_expr_node(Checker *c, Node *n, Value *out);
static void check_wrapping(Checker *c, Node *n, Value *out, const Type *dest);
static void check_block(Checker *c, Node *block);
static void check_statement(Checker *c, Node *n);

static Type T_I8 = {TY_I8, NULL, 0, NULL, 0, 0, 0, 0};
static Type T_I16 = {TY_I16, NULL, 0, NULL, 0, 0, 0, 0};
static Type T_I32 = {TY_I32, NULL, 0, NULL, 0, 0, 0, 0};
static Type T_I64 = {TY_I64, NULL, 0, NULL, 0, 0, 0, 0};
static Type T_U8 = {TY_U8, NULL, 0, NULL, 0, 0, 0, 0};
static Type T_U16 = {TY_U16, NULL, 0, NULL, 0, 0, 0, 0};
static Type T_U32 = {TY_U32, NULL, 0, NULL, 0, 0, 0, 0};
static Type T_U64 = {TY_U64, NULL, 0, NULL, 0, 0, 0, 0};
static Type T_F64 = {TY_F64, NULL, 0, NULL, 0, 0, 0, 0};
static Type T_BOOL = {TY_BOOL, NULL, 0, NULL, 0, 0, 0, 0};
static Type T_VOID = {TY_VOID, NULL, 0, NULL, 0, 0, 0, 0};
static Type T_LITERAL = {TY_LITERAL, NULL, 0, NULL, 0, 0, 0, 0};
static Type T_FLOAT_LITERAL = {TY_FLOAT_LITERAL, NULL, 0, NULL, 0, 0, 0, 0};
static Type TYPE_UNDEFINED = {TY_UNDEFINED, NULL, 0, NULL, 0, 0, 0, 0};
static Type TYPE_STRING = {TY_STRING, NULL, 0, NULL, 0, 0, 0, 0};

/* err
 *
 *   static void err(const Checker *c, const Node *n, const char *message, const char *detail);
 *
 * Reports a compile error at a node.
 *
 * Parameters
 *   c       - the checker
 *   n       - where
 *   message - what is wrong
 *   detail  - the text it is about, or NULL
 *
 * Return value
 *   Does not return.
 */
static void err(const Checker *c, const Node *n, const char *message, const char *detail)
{
    (void)c;
    mf_error(n->file, n->line, n->col, message, detail);
}

/* is_signed
 *
 *   static int is_signed(const Type *t);
 *
 * Tests for a signed integer type, the ones that can hold Undefined.
 *
 * Parameters
 *   t - the type
 *
 * Return value
 *   1 for i8 to i64, otherwise 0.
 */
static int is_signed(const Type *t)
{
    return t->kind == TY_I8 || t->kind == TY_I16 || t->kind == TY_I32 || t->kind == TY_I64;
}

/* is_unsigned
 *
 *   static int is_unsigned(const Type *t);
 *
 * Tests for an unsigned integer type, which wraps and has no Undefined.
 *
 * Parameters
 *   t - the type
 *
 * Return value
 *   1 for u8 to u64, otherwise 0.
 */
static int is_unsigned(const Type *t)
{
    return t->kind == TY_U8 || t->kind == TY_U16 || t->kind == TY_U32 || t->kind == TY_U64;
}

/* is_integer
 *
 *   static int is_integer(const Type *t);
 *
 * Tests for any integer type, not counting a literal that has no type yet.
 *
 * Parameters
 *   t - the type
 *
 * Return value
 *   1 for i8 to i64 and u8 to u64, otherwise 0.
 */
static int is_integer(const Type *t)
{
    return is_signed(t) || is_unsigned(t);
}

/* can_be_undefined
 *
 *   static int can_be_undefined(const Type *t);
 *
 * Tests whether a type can hold Undefined.
 *
 * Parameters
 *   t - the type
 *
 * Return value
 *   1 for a signed integer or a pointer, otherwise 0. A range type never holds Undefined.
 */
static int can_be_undefined(const Type *t)
{
    if (t->has_range) {
        return 0;
    }
    return is_signed(t) || t->kind == TY_PTR;
}

/* type_limits
 *
 *   static int type_limits(const Type *t, int64_t *lo, int64_t *hi);
 *
 * Gives the numbers a type holds. For a signed type the lowest pattern is Undefined, so the range is symmetric. A range type holds its range.
 *
 * Parameters
 *   t  - the type
 *   lo - receives the lowest
 *   hi - receives the highest
 *
 * Return value
 *   1 if the limits fit in an int64_t, and 0 for u64, whose highest number does not.
 */
static int type_limits(const Type *t, int64_t *lo, int64_t *hi)
{
    if (t->has_range) {
        *lo = t->lo;
        *hi = t->hi;
        return 1;
    }
    switch (t->kind) {
    case TY_I8: *lo = -127; *hi = 127; return 1;
    case TY_I16: *lo = -32767; *hi = 32767; return 1;
    case TY_I32: *lo = -2147483647LL; *hi = 2147483647LL; return 1;
    case TY_I64: *lo = -I64_MAX; *hi = I64_MAX; return 1;
    case TY_U8: *lo = 0; *hi = 255; return 1;
    case TY_U16: *lo = 0; *hi = 65535; return 1;
    case TY_U32: *lo = 0; *hi = 4294967295LL; return 1;
    default: return 0;
    }
}

/* type_name
 *
 *   static const char *type_name(const Type *t);
 *
 * Writes a type for an error message.
 *
 * Parameters
 *   t - the type
 *
 * Return value
 *   A new string, which lasts as long as the compiler runs.
 */
static const char *type_name(const Type *t)
{
    char *s = malloc(256);
    const char *base = NULL;
    if (s == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    switch (t->kind) {
    case TY_I8: base = "i8"; break;
    case TY_I16: base = "i16"; break;
    case TY_I32: base = "i32"; break;
    case TY_I64: base = "i64"; break;
    case TY_U8: base = "u8"; break;
    case TY_U16: base = "u16"; break;
    case TY_U32: base = "u32"; break;
    case TY_U64: base = "u64"; break;
    case TY_F64: base = "f64"; break;
    case TY_BOOL: base = "bool"; break;
    case TY_VOID: base = "void"; break;
    case TY_STRUCT: base = t->def->text; break;
    case TY_LITERAL: base = "a number"; break;
    case TY_FLOAT_LITERAL: base = "a float"; break;
    case TY_UNDEFINED: base = "Undefined"; break;
    case TY_STRING: base = "a string"; break;
    case TY_ARRAY:
        if (t->len < 0) {
            snprintf(s, 256, "%s[]", type_name(t->elem));
        } else {
            snprintf(s, 256, "%s[%lld]", type_name(t->elem), (long long)t->len);
        }
        return s;
    case TY_PTR:
        snprintf(s, 256, "%s *", type_name(t->elem));
        return s;
    }
    if (t->has_range) {
        snprintf(s, 256, "%s in %lld..%lld", base, (long long)t->lo, (long long)t->hi + 1);
    } else {
        snprintf(s, 256, "%s%s", t->modulo ? "modulo " : "", base);
    }
    return s;
}

/* same_type
 *
 *   static int same_type(const Type *a, const Type *b);
 *
 * Compares two types exactly, ranges included. This is the test for what is inside an array or behind a pointer, since whatever is written
 * through one has to keep the other's promise.
 *
 * Parameters
 *   a - one type
 *   b - the other
 *
 * Return value
 *   1 if they are the same, otherwise 0.
 */
static int same_type(const Type *a, const Type *b)
{
    if (a->kind != b->kind || a->has_range != b->has_range || (a->has_range && (a->lo != b->lo || a->hi != b->hi))) {
        return 0;
    }
    switch (a->kind) {
    case TY_STRUCT: return a->def == b->def;
    case TY_PTR: return same_type(a->elem, b->elem);
    case TY_ARRAY: return a->len == b->len && same_type(a->elem, b->elem);
    default: return 1;
    }
}

/* type_equal
 *
 *   static int type_equal(const Type *a, const Type *b);
 *
 * Compares two types. There are no implicit conversions, so this is what decides whether a value fits. A number's range is left out at the
 * top, since a value is a copy, and adopt checks a range type's range itself. Inside an array or behind a pointer it counts.
 *
 * Parameters
 *   a - one type
 *   b - the other
 *
 * Return value
 *   1 if they are the same, otherwise 0.
 */
static int type_equal(const Type *a, const Type *b)
{
    if (a->kind != b->kind) {
        return 0;
    }
    switch (a->kind) {
    case TY_STRUCT: return a->def == b->def;
    case TY_PTR: return same_type(a->elem, b->elem);
    case TY_ARRAY: return a->len == b->len && same_type(a->elem, b->elem);
    default: return 1;
    }
}

/* range_holds
 *
 *   static int range_holds(const Type *outer, const Type *inner);
 *
 * Tests whether every value of one type is a value of another of the same kind. Only the ranges differ: a type with no range holds any range,
 * and a range type holds a range inside its own.
 *
 * Parameters
 *   outer - the type that has to hold the values
 *   inner - the type they come from
 *
 * Return value
 *   1 if it holds them, otherwise 0.
 */
static int range_holds(const Type *outer, const Type *inner)
{
    if (!outer->has_range) {
        return 1;
    }
    return inner->has_range && inner->lo >= outer->lo && inner->hi <= outer->hi;
}

/* borrow_fits
 *
 *   static int borrow_fits(const Type *param, const Type *arg, int edit);
 *
 * Tests whether a value can be borrowed by a parameter. It is the same type, or param leaves out the length of an array
 * with the same elements. A range has to match exactly for edit, since the function writes through the borrow and the owner
 * keeps its promise. A read borrow can be wider than what it borrows, or have no range at all.
 *
 * Parameters
 *   param - the parameter's type
 *   arg   - the argument's type
 *   edit  - 1 for an edit parameter
 *
 * Return value
 *   1 if it fits, otherwise 0.
 */
static int borrow_fits(const Type *param, const Type *arg, int edit)
{
    const Type *p = param;
    const Type *a = arg;
    if (param->kind == TY_ARRAY && param->len < 0) {
        if (arg->kind != TY_ARRAY) {
            return 0;
        }
        p = param->elem;
        a = arg->elem;
    } else if (param->kind == TY_ARRAY) {
        if (arg->kind != TY_ARRAY || arg->len != param->len) {
            return 0;
        }
        p = param->elem;
        a = arg->elem;
    }
    if (edit || p->kind == TY_ARRAY || p->kind == TY_PTR) {
        return same_type(p, a);
    }
    return type_equal(p, a) && range_holds(p, a);
}

/* new_type
 *
 *   static Type *new_type(TypeKind kind, Type *elem, int64_t len, const Node *def);
 *
 * Makes a type.
 *
 * Parameters
 *   kind - its kind
 *   elem - for an array or pointer, what it holds, otherwise NULL
 *   len  - for an array, its length, or -1 for an unsized borrow
 *   def  - for a struct, its declaration, otherwise NULL
 *
 * Return value
 *   The type, which lasts as long as the compiler runs.
 */
static Type *new_type(TypeKind kind, Type *elem, int64_t len, const Node *def)
{
    Type *t = malloc(sizeof(Type));
    if (t == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    memset(t, 0, sizeof(Type));
    t->kind = kind;
    t->elem = elem;
    t->len = len;
    t->def = def;
    return t;
}

/* find_item
 *
 *   static Node *find_item(const Checker *c, NodeKind kind, const char *name);
 *
 * Looks up a top-level declaration.
 *
 * Parameters
 *   c    - the checker
 *   kind - N_STRUCT, N_FUNC, N_HOST or N_GVAR
 *   name - its name
 *
 * Return value
 *   The node, or NULL if there is none.
 */
static Node *find_item(const Checker *c, NodeKind kind, const char *name)
{
    Node *n;
    for (n = c->program->a; n != NULL; n = n->next) {
        if (n->kind == kind && strcmp(n->text, name) == 0) {
            return n;
        }
    }
    return NULL;
}

/* constant_length
 *
 *   static int64_t constant_length(Checker *c, Node *n);
 *
 * Works out an array's length, which has to be known at compile time. A label gets here already replaced.
 *
 * Parameters
 *   c - the checker
 *   n - the expression between the brackets
 *
 * Return value
 *   The length, above 0.
 *
 * Errors
 *   A compile error if it is not a constant, or not above 0.
 */
static int64_t constant_length(Checker *c, Node *n)
{
    Value v;
    check_expr(c, n, &v);
    if (v.type->kind != TY_LITERAL || v.is_big || !v.has_range) {
        err(c, n, "an array's length has to be a constant", NULL);
    }
    if (v.lo <= 0) {
        err(c, n, "an array's length has to be above 0", NULL);
    }
    return v.lo;
}

/* constant_bound
 *
 *   static int64_t constant_bound(Checker *c, Node *n);
 *
 * Works out one end of a range type, which has to be known at compile time.
 *
 * Parameters
 *   c - the checker
 *   n - the expression
 *
 * Return value
 *   The number.
 *
 * Errors
 *   A compile error if it is not a constant that fits in 64 bits.
 */
static int64_t constant_bound(Checker *c, Node *n)
{
    Value v;
    check_expr(c, n, &v);
    if (v.type->kind != TY_LITERAL || v.is_big || !v.has_range) {
        err(c, n, "a range type's ends have to be constants", NULL);
    }
    n->type = &T_I64;
    return v.lo;
}

/* zero_fits
 *
 *   static int zero_fits(const Type *t);
 *
 * Tests whether memory that starts at zero holds a valid value of a type. It does unless the type is a range that leaves 0 out, which matters
 * wherever memory is cleared rather than written: arrays, struct fields, globals with no initial value, and what alloc gives.
 *
 * Parameters
 *   t - the type
 *
 * Return value
 *   1 if zero is a value of it, otherwise 0.
 */
static int zero_fits(const Type *t)
{
    return !t->has_range || (t->lo <= 0 && t->hi >= 0);
}

/* plain
 *
 *   static Type *plain(Type *t);
 *
 * Gives a range type's type without its range, which is the type of arithmetic on it: x + 1 is not promised to stay in x's range.
 *
 * Parameters
 *   t - the type
 *
 * Return value
 *   The same type with no range, or t itself if it has none.
 */
static Type *plain(Type *t)
{
    if (!t->has_range) {
        return t;
    }
    switch (t->kind) {
    case TY_I8: return &T_I8;
    case TY_I16: return &T_I16;
    case TY_I32: return &T_I32;
    case TY_I64: return &T_I64;
    case TY_U8: return &T_U8;
    case TY_U16: return &T_U16;
    case TY_U32: return &T_U32;
    case TY_U64: return &T_U64;
    default: return t;
    }
}

/* type_has_range
 *
 *   static int type_has_range(const Type *t);
 *
 * Tests whether a range type is anywhere in a type: itself, its elements, what it points at, or a struct's fields. A host writes memory
 * without the checker seeing it, so nothing it touches can carry a promise.
 *
 * Parameters
 *   t - the type
 *
 * Return value
 *   1 if there is one, otherwise 0.
 */
static int type_has_range(const Type *t)
{
    const Node *f;
    if (t->has_range) {
        return 1;
    }
    if (t->kind == TY_ARRAY || t->kind == TY_PTR) {
        return type_has_range(t->elem);
    }
    if (t->kind == TY_STRUCT) {
        for (f = t->def->a; f != NULL; f = f->next) {
            if (f->type != NULL && type_has_range(f->type)) {
                return 1;
            }
        }
    }
    return 0;
}

/* type_of
 *
 *   static Type *type_of(Checker *c, const Node *n);
 *
 * Turns a written type into a Type. u8[H][W] is H arrays of W bytes, and i64 in 0..100 is a range type, from 0 to 99, which is never
 * Undefined.
 *
 * Parameters
 *   c - the checker
 *   n - the N_TYPE node
 *
 * Return value
 *   The type.
 *
 * Errors
 *   A compile error for a struct that does not exist, or an array of void. A range has to be of an integer type, not modulo, not empty, inside
 *   the type, and has to hold 0 for an array's elements, which start cleared.
 */
static Type *type_of(Checker *c, const Node *n)
{
    Type *base;
    int64_t lens[16];
    int count = 0;
    Node *d;
    const char *s = n->text;
    if (strcmp(s, "i8") == 0) { base = &T_I8; }
    else if (strcmp(s, "i16") == 0) { base = &T_I16; }
    else if (strcmp(s, "i32") == 0) { base = &T_I32; }
    else if (strcmp(s, "i64") == 0) { base = &T_I64; }
    else if (strcmp(s, "u8") == 0) { base = &T_U8; }
    else if (strcmp(s, "u16") == 0) { base = &T_U16; }
    else if (strcmp(s, "u32") == 0) { base = &T_U32; }
    else if (strcmp(s, "u64") == 0) { base = &T_U64; }
    else if (strcmp(s, "f64") == 0) { base = &T_F64; }
    else if (strcmp(s, "bool") == 0) { base = &T_BOOL; }
    else if (strcmp(s, "void") == 0) { base = &T_VOID; }
    else if (strcmp(s, "ptr") == 0) { base = new_type(TY_PTR, type_of(c, n->b), 0, NULL); }
    else {
        const Node *def = find_item(c, N_STRUCT, s);
        if (def == NULL) {
            err(c, n, "this type does not exist", s);
        }
        base = new_type(TY_STRUCT, NULL, 0, def);
    }
    for (d = n->a; d != NULL; d = d->next) {
        if (count == 16) {
            err(c, n, "too many array dimensions", NULL);
        }
        lens[count] = d->kind == N_UNSIZED ? -1 : constant_length(c, d);
        count = count + 1;
    }
    if (count > 0 && base->kind == TY_VOID) {
        err(c, n, "there are no arrays of void", NULL);
    }
    if (n->flag) {
        if (!is_unsigned(base)) {
            err(c, n, "only an unsigned type can be modulo, not", s);
        }
        base = new_type(base->kind, NULL, 0, NULL);
        base->modulo = 1;
    }
    if (n->c != NULL) {
        int64_t from = constant_bound(c, n->c);
        int64_t to = constant_bound(c, n->d);
        int64_t tlo;
        int64_t thi;
        if (!is_integer(base)) {
            err(c, n, "only an integer type can have a range, not", s);
        }
        if (base->modulo) {
            err(c, n, "a modulo type wraps, so it cannot also have a range", NULL);
        }
        if (to <= from) {
            err(c, n, "this range is empty:|the end comes after the start, and is left out, so 0..10 is 0 to 9", NULL);
        }
        if (!type_limits(base, &tlo, &thi)) {
            tlo = 0;
            thi = I64_MAX;
        }
        if (from < tlo || to - 1 > thi) {
            err(c, n, "this range does not fit in", s);
        }
        base = new_type(base->kind, NULL, 0, NULL);
        base->has_range = 1;
        base->lo = from;
        base->hi = to - 1;
    }
    if (count > 0 && !zero_fits(base)) {
        err(c, n, "an array's elements start at 0, and this range leaves 0 out:|start the range at or below 0", NULL);
    }
    while (count > 0) {
        count = count - 1;
        base = new_type(TY_ARRAY, base, lens[count], NULL);
    }
    return base;
}

/* safe_add
 *
 *   static int safe_add(int64_t a, int64_t b, int64_t *r);
 *
 * Adds, unless that would overflow, which C leaves undefined.
 *
 * Parameters
 *   a - one number
 *   b - the other
 *   r - receives the sum
 *
 * Return value
 *   1 on success, 0 if it would overflow.
 */
static int safe_add(int64_t a, int64_t b, int64_t *r)
{
    if ((b > 0 && a > I64_MAX - b) || (b < 0 && a < -I64_MAX - b)) {
        return 0;
    }
    *r = a + b;
    return 1;
}

/* safe_mul
 *
 *   static int safe_mul(int64_t a, int64_t b, int64_t *r);
 *
 * Multiplies, unless that would overflow, which C leaves undefined.
 *
 * Parameters
 *   a - one number
 *   b - the other
 *   r - receives the product
 *
 * Return value
 *   1 on success, 0 if it would overflow.
 */
static int safe_mul(int64_t a, int64_t b, int64_t *r)
{
    if (a == 0 || b == 0) {
        *r = 0;
        return 1;
    }
    if (a > 0 ? (b > 0 ? a > I64_MAX / b : b < -I64_MAX / a) : (b > 0 ? a < -I64_MAX / b : b < I64_MAX / a)) {
        return 0;
    }
    *r = a * b;
    return 1;
}

/* range_op
 *
 *   static int range_op(char op, const Value *a, const Value *b, int64_t *lo, int64_t *hi);
 *
 * Works out the range of a + b, a - b or a * b from the ranges of a and b.
 *
 * Parameters
 *   op - '+', '-' or '*'
 *   a  - the left value, with a range
 *   b  - the right value, with a range
 *   lo - receives the lowest result
 *   hi - receives the highest result
 *
 * Return value
 *   1 on success, 0 if the bounds themselves overflow an int64_t.
 */
static int range_op(char op, const Value *a, const Value *b, int64_t *lo, int64_t *hi)
{
    if (op == '+') {
        return safe_add(a->lo, b->lo, lo) && safe_add(a->hi, b->hi, hi);
    }
    if (op == '-') {
        return safe_add(a->lo, -b->hi, lo) && safe_add(a->hi, -b->lo, hi);
    }
    {
        int64_t p[4];
        int i;
        if (!safe_mul(a->lo, b->lo, &p[0]) || !safe_mul(a->lo, b->hi, &p[1])
            || !safe_mul(a->hi, b->lo, &p[2]) || !safe_mul(a->hi, b->hi, &p[3])) {
            return 0;
        }
        *lo = p[0];
        *hi = p[0];
        for (i = 1; i < 4; i = i + 1) {
            if (p[i] < *lo) { *lo = p[i]; }
            if (p[i] > *hi) { *hi = p[i]; }
        }
        return 1;
    }
}

/* value_of_type
 *
 *   static void value_of_type(Value *v, Type *t, int proved);
 *
 * Describes a value of a type about which nothing more is known. A proved number of a narrow type has its type's range, and
 * anything that cannot hold Undefined is always proved, a range type with its range.
 *
 * Parameters
 *   v      - receives the description
 *   t      - the type
 *   proved - whether it is proved not to be Undefined, for a type that could be
 *
 * Return value
 *   None.
 */
static void value_of_type(Value *v, Type *t, int proved)
{
    int64_t lo;
    int64_t hi;
    memset(v, 0, sizeof(Value));
    v->type = t;
    v->proved = can_be_undefined(t) ? proved : 1;
    if (v->proved && type_limits(t, &lo, &hi) && (t->kind != TY_I64 || t->has_range)) {
        v->has_range = 1;
        v->lo = lo;
        v->hi = hi;
    }
}

/* adopt
 *
 *   static void adopt(const Checker *c, const Node *n, Value *v, Type *want);
 *
 * Gives an untyped literal its type from where it is used, and checks everything else is already that type. There are no
 * implicit conversions, so anything else is an error.
 *
 * Parameters
 *   c    - the checker
 *   n    - the expression, for the error message
 *   v    - the value, updated in place
 *   want - the type it has to be
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error for a literal that does not fit the type, Undefined given to a type that cannot hold it, a value not proved inside a
 *   range type's range, or any other mismatch, which needs an as.
 */
static void adopt(const Checker *c, const Node *n, Value *v, Type *want)
{
    int64_t lo;
    int64_t hi;
    if (want->has_range && v->type->kind != TY_LITERAL && v->type->kind != TY_UNDEFINED) {
        /* Static: a buffer here changes adopt's frame size, and CompCert 3.18 on arm64 can bus-error on entry to some frame sizes. */
        static char message[200];
        adopt(c, n, v, plain(want));
        if (!v->proved || !v->has_range || v->lo < want->lo || v->hi > want->hi) {
            snprintf(message, sizeof message, "this is not proved to be inside %s|test it first, like if (x in %lld..%lld)", type_name(want),
                     (long long)want->lo, (long long)want->hi + 1);
            err(c, n, message, NULL);
        }
        v->type = want;
        return;
    }
    if (v->type->kind == TY_LITERAL) {
        if (want->kind == TY_F64) {
            v->type = want;
            return;
        }
        if (!is_integer(want)) {
            err(c, n, "a number cannot be", type_name(want));
        }
        if (v->is_big) {
            if (want->kind != TY_U64 || want->has_range) {
                err(c, n, "this number does not fit in", type_name(want));
            }
        } else if (want->kind == TY_U64 && !want->has_range) {
            if (v->lo < 0) {
                err(c, n, "this number does not fit in", type_name(want));
            }
        } else {
            type_limits(want, &lo, &hi);
            if (v->lo < lo || v->hi > hi) {
                err(c, n, "this number does not fit in", type_name(want));
            }
        }
        v->type = want;
        v->is_big = 0;
        return;
    }
    if (v->type->kind == TY_FLOAT_LITERAL && want->kind == TY_F64) {
        v->type = want;
        return;
    }
    if (v->type->kind == TY_UNDEFINED) {
        if (!can_be_undefined(want)) {
            err(c, n, "this type cannot hold Undefined:", type_name(want));
        }
        v->type = want;
        v->proved = 0;
        return;
    }
    if (!type_equal(v->type, want)) {
        char message[320];
        snprintf(message, sizeof message, "there are no implicit conversions: this is %s, and it needs to be", type_name(v->type));
        err(c, n, message, type_name(want));
    }
}

/* find_var
 *
 *   static Var *find_var(Checker *c, const char *name);
 *
 * Looks up a variable in scope.
 *
 * Parameters
 *   c    - the checker
 *   name - its name
 *
 * Return value
 *   The variable, or NULL if there is none.
 */
static Var *find_var(Checker *c, const char *name)
{
    int i;
    for (i = c->var_count - 1; i >= 0; i = i - 1) {
        if (strcmp(c->vars[i].name, name) == 0) {
            return &c->vars[i];
        }
    }
    return NULL;
}

/* add_var
 *
 *   static Var *add_var(Checker *c, const Node *n, const char *name, Type *type);
 *
 * Declares a variable. Shadowing is refused, so one name means one thing at a time.
 *
 * Parameters
 *   c    - the checker
 *   n    - where, for an error message
 *   name - its name
 *   type - its type
 *
 * Return value
 *   The variable, with nothing proved, and counted as having a value, which a local declared with none then clears.
 *
 * Errors
 *   A compile error if the name is taken by a variable, a function or a struct, or if a function has too many variables.
 */
static Var *add_var(Checker *c, const Node *n, const char *name, Type *type)
{
    Var *v;
    if (type->kind == TY_VOID) {
        err(c, n, "a variable cannot be void:", name);
    }
    if (find_var(c, name) != NULL || find_item(c, N_FUNC, name) != NULL || find_item(c, N_HOST, name) != NULL
        || find_item(c, N_STRUCT, name) != NULL) {
        err(c, n, "this name is already taken", name);
    }
    if (c->var_count == MAX_VARS) {
        err(c, n, "too many variables", NULL);
    }
    v = &c->vars[c->var_count];
    c->var_count = c->var_count + 1;
    memset(v, 0, sizeof(Var));
    v->name = name;
    v->type = type;
    v->proved = !can_be_undefined(type);
    v->has_value = 1;
    return v;
}

/* forget_var
 *
 *   static void forget_var(Var *v);
 *
 * Drops everything proved about a variable, apart from what its type guarantees.
 *
 * Parameters
 *   v - the variable
 *
 * Return value
 *   None.
 */
static void forget_var(Var *v)
{
    Value d;
    value_of_type(&d, v->type, 0);
    v->proved = d.proved;
    v->has_range = d.has_range;
    v->lo = d.lo;
    v->hi = d.hi;
    v->below = NULL;
}

/* root_name
 *
 *   static const char *root_name(const Node *n);
 *
 * Finds the variable an lvalue is part of.
 *
 * Parameters
 *   n - the expression
 *
 * Return value
 *   The name, for a name, an index or a field, otherwise NULL.
 */
static const char *root_name(const Node *n)
{
    while (n->kind == N_INDEX || n->kind == N_MEMBER || n->kind == N_DEREF) {
        n = n->a;
    }
    return n->kind == N_NAME ? n->text : NULL;
}

/* calls_free
 *
 *   static int calls_free(const Checker *c, const Node *n);
 *
 * Tests whether code calls free, or a function already known to be able to. Every file is compiled together and there are no function pointers, so this sees
 * every call there is.
 *
 * Parameters
 *   c - the checker
 *   n - the code, and everything after it in its list if n is in one
 *
 * Return value
 *   1 if it could free something, otherwise 0.
 */
static int calls_free(const Checker *c, const Node *n)
{
    for (; n != NULL; n = n->next) {
        if (n->kind == N_CALL) {
            const Node *def = find_item(c, N_FUNC, n->text);
            if (strcmp(n->text, "free") == 0 || (def != NULL && def->may_free)) {
                return 1;
            }
        }
        if (calls_free(c, n->a) || calls_free(c, n->b) || calls_free(c, n->c) || calls_free(c, n->d)) {
            return 1;
        }
    }
    return 0;
}

/* expr_may_free
 *
 *   static int expr_may_free(const Checker *c, const Node *n);
 *
 * Tests whether working out one expression could free something, leaving out whatever follows it in a list.
 *
 * Parameters
 *   c - the checker
 *   n - the expression
 *
 * Return value
 *   1 if it could, otherwise 0.
 */
static int expr_may_free(const Checker *c, const Node *n)
{
    if (n->kind == N_CALL) {
        const Node *def = find_item(c, N_FUNC, n->text);
        if (strcmp(n->text, "free") == 0 || (def != NULL && def->may_free)) {
            return 1;
        }
    }
    return calls_free(c, n->a) || calls_free(c, n->b) || calls_free(c, n->c) || calls_free(c, n->d);
}

/* find_freeing_functions
 *
 *   static void find_freeing_functions(const Checker *c);
 *
 * Marks every function that could free something, directly or through what it calls, repeating until nothing changes, which is what handles recursion.
 *
 * Parameters
 *   c - the checker
 *
 * Return value
 *   None.
 */
static void find_freeing_functions(const Checker *c)
{
    int changed = 1;
    while (changed) {
        Node *f;
        changed = 0;
        for (f = c->program->a; f != NULL; f = f->next) {
            if (f->kind == N_FUNC && !f->may_free && calls_free(c, f->c)) {
                f->may_free = 1;
                changed = 1;
            }
        }
    }
}

/* through_pointer
 *
 *   static int through_pointer(const Node *n);
 *
 * Tests whether a place in memory is reached by following a pointer, so that freeing could take it away. Its parts have to be checked already.
 *
 * Parameters
 *   n - the expression
 *
 * Return value
 *   1 if it is, otherwise 0.
 */
static int through_pointer(const Node *n)
{
    for (; n->kind == N_INDEX || n->kind == N_MEMBER || n->kind == N_DEREF; n = n->a) {
        if (n->kind == N_DEREF || n->a->type->kind == TY_PTR) {
            return 1;
        }
    }
    return 0;
}

/* after_call
 *
 *   static void after_call(Checker *c);
 *
 * Drops what any call could change: a global could be written, and a pointer could be freed. So an index proved below the length of a global's array or
 * of what a pointer points at no longer is, as it could be a different, shorter one now, even though the index itself did not change.
 *
 * Parameters
 *   c - the checker
 *
 * Return value
 *   None.
 */
static void after_call(Checker *c)
{
    int i;
    for (i = 0; i < c->var_count; i = i + 1) {
        if (c->vars[i].is_global || c->vars[i].type->kind == TY_PTR) {
            forget_var(&c->vars[i]);
        }
        if (c->vars[i].below != NULL) {
            const Var *array = find_var(c, c->vars[i].below);
            if (array == NULL || array->is_global || array->type->kind == TY_PTR) {
                c->vars[i].below = NULL;
            }
        }
    }
}

/* writes_var
 *
 *   static int writes_var(const Checker *c, const Node *n, const char *name);
 *
 * Tests whether code could change what is proved about a variable: by assigning to the variable itself, or by passing it to an edit parameter or
 * free. Writing an element or a field does not count, as nothing is proved about those, and a pointer stays the same pointer.
 *
 * Parameters
 *   c    - the checker
 *   n    - the code, and everything after it in its list if n is in one
 *   name - the variable
 *
 * Return value
 *   1 if it could, otherwise 0.
 */
static int writes_var(const Checker *c, const Node *n, const char *name)
{
    for (; n != NULL; n = n->next) {
        if ((n->kind == N_ASSIGN || n->kind == N_STEP) && n->a->kind == N_NAME && strcmp(n->a->text, name) == 0) {
            return 1;
        }
        if (n->kind == N_CALL) {
            const Node *arg;
            const Node *def = find_item(c, N_FUNC, n->text);
            const Node *param;
            if (def == NULL) {
                def = find_item(c, N_HOST, n->text);
            }
            param = def != NULL ? def->b : NULL;
            for (arg = n->a; arg != NULL; arg = arg->next) {
                const char *root = root_name(arg);
                int edits = def == NULL || (param != NULL && param->flag == PASS_EDIT);
                if (edits && root != NULL && strcmp(root, name) == 0) {
                    return 1;
                }
                if (param != NULL) {
                    param = param->next;
                }
            }
        }
        if (n->kind != N_TYPE && (writes_var(c, n->a, name) || writes_var(c, n->b, name) || writes_var(c, n->c, name) || writes_var(c, n->d, name))) {
            return 1;
        }
    }
    return 0;
}

/* has_call
 *
 *   static int has_call(const Node *n);
 *
 * Tests whether code holds a call.
 *
 * Parameters
 *   n - the code, and everything after it in its list if n is in one
 *
 * Return value
 *   1 if it does, otherwise 0.
 */
static int has_call(const Node *n)
{
    for (; n != NULL; n = n->next) {
        if (n->kind == N_CALL || has_call(n->a) || has_call(n->b) || has_call(n->c) || has_call(n->d)) {
            return 1;
        }
    }
    return 0;
}

/* forget_written
 *
 *   static void forget_written(Checker *c, const Node *code);
 *
 * Drops what is proved about every variable some code could write, and what any call in it could change. A loop's body may
 * run many times, and either branch of an if may run, so what they write cannot be relied on afterwards.
 *
 * Parameters
 *   c    - the checker
 *   code - the code. Only this one node is looked at, not its list.
 *
 * Return value
 *   None.
 */
static void forget_written(Checker *c, const Node *code)
{
    int i;
    if (code == NULL) {
        return;
    }
    for (i = 0; i < c->var_count; i = i + 1) {
        if (writes_var(c, code->a, c->vars[i].name) || writes_var(c, code->b, c->vars[i].name)
            || writes_var(c, code->c, c->vars[i].name) || writes_var(c, code->d, c->vars[i].name)) {
            forget_var(&c->vars[i]);
        }
    }
    if (has_call(code->a) || has_call(code->b) || has_call(code->c) || has_call(code->d)) {
        after_call(c);
    }
}

/* forget_effects
 *
 *   static void forget_effects(Checker *c, const Node *code);
 *
 * Forgets what is proved about everything that running some code once could have changed: what it assigns or lends to edit, and, if it calls
 * anything, the globals and pointers.
 *
 * Parameters
 *   c    - the checker
 *   code - an expression, or a block. Its own node counts too
 *
 * Return value
 *   None.
 */
static void forget_effects(Checker *c, const Node *code)
{
    int i;
    for (i = 0; i < c->var_count; i = i + 1) {
        if (writes_var(c, code, c->vars[i].name)) {
            forget_var(&c->vars[i]);
        }
    }
    if (has_call(code)) {
        after_call(c);
    }
}

/* ends_flow
 *
 *   static int ends_flow(const Node *n);
 *
 * Tests whether control can never reach what comes after a statement.
 *
 * Parameters
 *   n - the statement, or NULL
 *
 * Return value
 *   1 for return, break, continue, a block ending in one, and an if whose branches both do. Otherwise 0.
 */
static int ends_flow(const Node *n)
{
    if (n == NULL) {
        return 0;
    }
    if (n->kind == N_RETURN || n->kind == N_BREAK || n->kind == N_CONTINUE) {
        return 1;
    }
    if (n->kind == N_BLOCK) {
        const Node *s = n->a;
        while (s != NULL && s->next != NULL) {
            s = s->next;
        }
        return ends_flow(s);
    }
    if (n->kind == N_IF) {
        return n->c != NULL && ends_flow(n->b) && ends_flow(n->c);
    }
    return 0;
}

/* narrow
 *
 *   static void narrow(Var *v, int64_t lo, int64_t hi);
 *
 * Applies a new range to a variable, keeping whichever bound is tighter.
 *
 * Parameters
 *   v  - the variable
 *   lo - the new lowest
 *   hi - the new highest
 *
 * Return value
 *   None. For a u64 with no known top, I64_MAX as hi leaves it with no range, as nothing is known.
 */
static void narrow(Var *v, int64_t lo, int64_t hi)
{
    int64_t tlo = -I64_MAX;
    int64_t thi = I64_MAX;
    if (!v->has_range) {
        if (!type_limits(v->type, &tlo, &thi)) {
            tlo = 0;
            thi = I64_MAX;
        }
        v->lo = tlo;
        v->hi = thi;
    }
    if (lo > v->lo) { v->lo = lo; }
    if (hi < v->hi) { v->hi = hi; }
    v->has_range = !(v->type->kind == TY_U64 && v->hi == I64_MAX);
}

/* learn_compare
 *
 *   static void learn_compare(Checker *c, const char *op, const Node *name, Node *other);
 *
 * Learns from name op other being true: from i < 10, that i is at most 9.
 *
 * Parameters
 *   c     - the checker
 *   op    - <, <=, >, >= or ==
 *   name  - the side that may be a variable
 *   other - the other side
 *
 * Return value
 *   None. Learns nothing if name is not a variable, or nothing is known about other.
 */
static void learn_compare(Checker *c, const char *op, const Node *name, Node *other)
{
    Var *v;
    Value w;
    if (name->kind != N_NAME) {
        return;
    }
    v = find_var(c, name->text);
    if (v == NULL || !is_integer(v->type)) {
        return;
    }
    check_expr(c, other, &w);
    if (strcmp(op, "<") == 0 && w.len_of != NULL) {
        v->below = w.len_of;
    }
    if (!w.has_range) {
        return;
    }
    if (strcmp(op, "<") == 0) {
        narrow(v, -I64_MAX, w.hi - 1);
    } else if (strcmp(op, "<=") == 0) {
        narrow(v, -I64_MAX, w.hi);
    } else if (strcmp(op, ">") == 0) {
        narrow(v, w.lo + 1, I64_MAX);
    } else if (strcmp(op, ">=") == 0) {
        narrow(v, w.lo, I64_MAX);
    } else if (strcmp(op, "==") == 0) {
        narrow(v, w.lo, w.hi);
    }
}

/* learn
 *
 *   static void learn(Checker *c, Node *cond, int sense);
 *
 * Learns what a condition being true or false says about variables. This is what makes a test written out in a program count as
 * a proof. A part that calls something teaches nothing, since the call could change what was compared, and it ends what the parts before
 * it taught about anything it could change: after g < 4 and f(), g may be anything.
 *
 * Parameters
 *   c     - the checker
 *   cond  - the condition, already checked
 *   sense - 1 if it held, 0 if it did not
 *
 * Return value
 *   None.
 *
 * Example
 *   After if (i in 0..W), i is in range inside the branch. After if (x is Undefined) { ret 1; }, x is proved from there on.
 */
static void learn(Checker *c, Node *cond, int sense)
{
    if (cond->kind == N_UNARY && strcmp(cond->text, "not") == 0) {
        learn(c, cond->a, !sense);
    } else if (cond->kind == N_BINARY && (strcmp(cond->text, "and") == 0 || strcmp(cond->text, "&") == 0) && sense) {
        learn(c, cond->a, 1);
        learn(c, cond->b, 1);
    } else if (cond->kind == N_BINARY && (strcmp(cond->text, "or") == 0 || strcmp(cond->text, "|") == 0) && !sense) {
        learn(c, cond->a, 0);
        learn(c, cond->b, 0);
    } else if (has_call(cond)) {
        forget_effects(c, cond);
    } else if (cond->kind == N_IS_UNDEFINED) {
        if (!sense && cond->a->kind == N_NAME) {
            Var *v = find_var(c, cond->a->text);
            if (v != NULL) {
                Value d;
                v->proved = 1;
                value_of_type(&d, v->type, 1);
                if (!v->has_range && d.has_range) {
                    v->has_range = 1;
                    v->lo = d.lo;
                    v->hi = d.hi;
                }
            }
        }
    } else if (cond->kind == N_IN) {
        if (sense) {
            learn_compare(c, ">=", cond->a, cond->b);
            learn_compare(c, "<", cond->a, cond->c);
        }
    } else if (cond->kind == N_BINARY) {
        static const char *const FLIP[][4] = {
            {"<", ">=", ">", "<="}, {"<=", ">", ">=", "<"}, {">", "<=", "<", ">="}, {">=", "<", "<=", ">"},
            {"==", "!=", "==", "!="}, {"!=", "==", "!=", "=="},
        };
        size_t i;
        for (i = 0; i < sizeof(FLIP) / sizeof(FLIP[0]); i = i + 1) {
            if (strcmp(cond->text, FLIP[i][0]) == 0) {
                learn_compare(c, sense ? FLIP[i][0] : FLIP[i][1], cond->a, cond->b);
                learn_compare(c, sense ? FLIP[i][2] : FLIP[i][3], cond->b, cond->a);
            }
        }
    }
}

/* require_proved
 *
 *   static void require_proved(const Checker *c, const Node *n, const Value *v, const char *use);
 *
 * Refuses a value that might be Undefined, where the language needs a real one.
 *
 * Parameters
 *   c   - the checker
 *   n   - the expression
 *   v   - its value
 *   use - what it is being used for, for the message
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error if it is not proved, saying how to prove it.
 */
static void require_proved(const Checker *c, const Node *n, const Value *v, const char *use)
{
    if (!v->proved) {
        char message[200];
        snprintf(message, sizeof message, "this could be Undefined, and it is used %s|test it with is Undefined, or use else or skip", use);
        err(c, n, message, NULL);
    }
}

/* check_call
 *
 *   static void check_call(Checker *c, Node *n, Value *out);
 *
 * Checks a call to a function, a host function, or free: the argument count, each argument's type, and how it is passed.
 *
 * Parameters
 *   c   - the checker
 *   n   - the N_CALL
 *   out - receives the result. A signed result or a pointer is never proved, as a signature does not say
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error for a function that does not exist, the wrong arguments, an edit of something read-only, a host call given a
 *   value that could be Undefined, or the same value borrowed twice when one of the borrows can write it.
 */
static void check_call(Checker *c, Node *n, Value *out)
{
    Node *def;
    Node *arg;
    Node *param;
    int is_host = 0;
    if (strcmp(n->text, "free") == 0) {
        Value p;
        Var *v;
        if (n->a == NULL || n->a->next != NULL) {
            err(c, n, "free takes one pointer", NULL);
        }
        check_expr(c, n->a, &p);
        if (p.type->kind != TY_PTR) {
            err(c, n->a, "free takes a pointer, not", type_name(p.type));
        }
        require_proved(c, n->a, &p, "by free");
        if (p.type->elem->kind != TY_ARRAY || p.type->elem->len >= 0) {
            err(c, n->a, "free takes what alloc gave, a T[] *, and this could only point at a global", type_name(p.type));
        }
        value_of_type(out, &T_VOID, 1);
        n->type = &T_VOID;
        v = n->a->kind == N_NAME ? find_var(c, n->a->text) : NULL;
        if (v != NULL) {
            forget_var(v);
        }
        after_call(c);
        return;
    }
    def = find_item(c, N_FUNC, n->text);
    if (def == NULL) {
        def = find_item(c, N_HOST, n->text);
        is_host = def != NULL;
    }
    if (def == NULL) {
        err(c, n, "this function does not exist", n->text);
    }
    param = def->b;
    for (arg = n->a; arg != NULL; arg = arg->next) {
        Value v;
        Type *want;
        if (param == NULL) {
            err(c, arg, "too many arguments to", n->text);
        }
        want = param->type;
        if (param->flag == PASS_VALUE) {
            check_wrapping(c, arg, &v, want);
        } else {
            check_expr(c, arg, &v);
        }
        if (param->flag == PASS_VALUE) {
            adopt(c, arg, &v, want);
            if (is_host) {
                require_proved(c, arg, &v, "by a host call");
            }
        } else if (arg->kind == N_STRING) {
            if (param->flag != PASS_READ || want->kind != TY_ARRAY || want->len >= 0 || want->elem->kind != TY_U8) {
                err(c, arg, "a string can only be passed to read u8[]", NULL);
            }
        } else {
            const char *root = root_name(arg);
            if (root == NULL) {
                err(c, arg, "only something with a place in memory can be borrowed", NULL);
            }
            if (!borrow_fits(want, v.type, param->flag == PASS_EDIT)) {
                char message[320];
                snprintf(message, sizeof message, "this is %s, and it needs to be", type_name(v.type));
                err(c, arg, message, type_name(want));
            }
            if (param->flag == PASS_EDIT) {
                Var *owner = find_var(c, root);
                const Node *other;
                if (owner != NULL && owner->read_only) {
                    err(c, arg, "this is read-only here, so it cannot be passed to edit", root);
                }
                for (other = n->a; other != NULL; other = other->next) {
                    const char *r2 = other == arg ? NULL : root_name(other);
                    if (r2 != NULL && strcmp(r2, root) == 0) {
                        err(c, arg, "this is borrowed twice, and one of them can write it:|borrow it once, or pass a copy", root);
                    }
                }
                if (owner != NULL) {
                    forget_var(owner);
                }
            }
        }
        param = param->next;
    }
    if (param != NULL) {
        err(c, n, "too few arguments to", n->text);
    }
    /* What a pointer points at cannot be freed while the call is using it, or before the call starts. */
    param = def->b;
    for (arg = n->a; arg != NULL; arg = arg->next) {
        if ((param->flag != PASS_VALUE || param->type->kind == TY_ARRAY || param->type->kind == TY_STRUCT)
            && arg->kind != N_STRING && through_pointer(arg)) {
            const Node *other;
            if (param->flag != PASS_VALUE && !is_host && def->may_free) {
                err(c, arg, "this borrows what a pointer points at, and this function could free it:|pass the pointer instead, and test it inside the function", n->text);
            }
            for (other = n->a; other != NULL; other = other->next) {
                if (other != arg && expr_may_free(c, other)) {
                    err(c, other, "working this out could free what another argument points at|work it out first, into a variable of its own", NULL);
                }
            }
        }
        param = param->next;
    }
    value_of_type(out, def->a->type, 0);
    n->type = def->a->type;
    after_call(c);
}

/* check_index
 *
 *   static void check_index(Checker *c, Node *n, Value *out);
 *
 * Checks a[i]. The index has to be proved a number and proved in range, and anything else is a compile error, so there is no hidden
 * check at runtime and no surprise stop.
 *
 * Parameters
 *   c   - the checker
 *   n   - the N_INDEX
 *   out - receives the element's value
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error if it is not an array, or the index is not an integer or not proved in range. An array behind a pointer also
 *   needs the pointer proved alive.
 */
static void check_index(Checker *c, Node *n, Value *out)
{
    Value base;
    Value idx;
    Type *array;
    check_expr(c, n->a, &base);
    array = base.type;
    if (array->kind == TY_PTR) {
        require_proved(c, n->a, &base, "as a pointer");
        array = array->elem;
    }
    if (array->kind != TY_ARRAY) {
        err(c, n->a, "only an array can be indexed, not", type_name(array));
    }
    check_expr(c, n->b, &idx);
    if (through_pointer(n) && expr_may_free(c, n->b)) {
        err(c, n->b, "working out this index could free what the pointer points at|work it out first, into a variable of its own", NULL);
    }
    if (idx.type->kind != TY_LITERAL && !is_integer(idx.type)) {
        err(c, n->b, "an index has to be an integer, not", type_name(idx.type));
    }
    require_proved(c, n->b, &idx, "as an index");
    if (array->len >= 0) {
        if (!idx.has_range || idx.lo < 0 || idx.hi >= array->len) {
            char message[120];
            snprintf(message, sizeof message, "this index is not proved to be inside the array, whose length is %lld|test it first, like if (i in 0..%lld)",
                     (long long)array->len, (long long)array->len);
            err(c, n->b, message, NULL);
        }
    } else {
        const char *root = root_name(n->a);
        if (idx.below == NULL || root == NULL || strcmp(idx.below, root) != 0 || !idx.has_range || idx.lo < 0) {
            err(c, n->b, "this index is not proved to be inside the array|test it first, like if (i in 0..a.len)", NULL);
        }
    }
    value_of_type(out, array->elem, 0);
    n->type = array->elem;
}

/* check_member
 *
 *   static void check_member(Checker *c, Node *n, Value *out);
 *
 * Checks a.field, through a pointer if a is one, and a.len for an array.
 *
 * Parameters
 *   c   - the checker
 *   n   - the N_MEMBER
 *   out - receives the field's value
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error if the field does not exist, or a pointer is not proved alive.
 */
static void check_member(Checker *c, Node *n, Value *out)
{
    Value base;
    Type *t;
    const Node *f;
    check_expr(c, n->a, &base);
    t = base.type;
    if (t->kind == TY_PTR) {
        require_proved(c, n->a, &base, "as a pointer");
        t = t->elem;
    }
    if (t->kind == TY_ARRAY && strcmp(n->text, "len") == 0) {
        value_of_type(out, &T_I64, 1);
        out->has_range = 1;
        out->lo = t->len >= 0 ? t->len : 0;
        out->hi = t->len >= 0 ? t->len : I64_MAX;
        out->len_of = t->len >= 0 ? NULL : root_name(n->a);
        n->type = &T_I64;
        return;
    }
    if (t->kind != TY_STRUCT) {
        err(c, n, "this has no fields, so not", n->text);
    }
    for (f = t->def->a; f != NULL; f = f->next) {
        if (strcmp(f->text, n->text) == 0) {
            value_of_type(out, f->type, 0);
            n->type = f->type;
            return;
        }
    }
    err(c, n, "this struct has no such field", n->text);
}

/* check_arith
 *
 *   static void check_arith(Checker *c, Node *n, Value *a, Value *b, Value *out);
 *
 * Checks +, -, *, / or % on two values of the same type. A signed result is proved only when the ranges show it cannot overflow, and an
 * unsigned one wraps. A divisor has to be proved not zero, and anything else is a compile error.
 *
 * Parameters
 *   c   - the checker
 *   n   - the N_BINARY
 *   a   - the left value
 *   b   - the right value
 *   out - receives the result
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error for a non-number, a divisor not proved non-zero, % on a float, or constant arithmetic that overflows.
 */
static void check_arith(Checker *c, Node *n, Value *a, Value *b, Value *out)
{
    char op = n->text[0];
    Type *t;
    int b_big;
    if (a->type->kind == TY_LITERAL && b->type->kind == TY_LITERAL) {
        if (a->is_big || b->is_big) {
            err(c, n, "this constant arithmetic does not fit in 64 bits", NULL);
        }
        memset(out, 0, sizeof(Value));
        out->type = &T_LITERAL;
        out->proved = 1;
        out->has_range = 1;
        if (op == '/' || op == '%') {
            if (b->lo == 0) {
                err(c, n, "this divides by zero", NULL);
            }
            out->lo = op == '/' ? a->lo / b->lo : a->lo % b->lo;
        } else if (!range_op(op, a, b, &out->lo, &out->hi)) {
            err(c, n, "this constant arithmetic does not fit in 64 bits", NULL);
        }
        out->hi = out->lo;
        n->type = &T_LITERAL;
        return;
    }
    b_big = b->is_big;
    a->type = plain(a->type);
    b->type = plain(b->type);
    if (a->type->kind == TY_LITERAL || a->type->kind == TY_FLOAT_LITERAL) {
        adopt(c, n->a, a, b->type);
    } else {
        adopt(c, n->b, b, a->type);
    }
    t = a->type;
    /* Wrapping is a property of the type: if either side wraps, the result does. */
    if (b->type->modulo && !t->modulo) {
        t = b->type;
    }
    n->type = t;
    if (t->kind == TY_F64) {
        if (op == '%') {
            err(c, n, "there is no % on floats", NULL);
        }
        value_of_type(out, t, 1);
        return;
    }
    if (!is_integer(t)) {
        err(c, n, "this arithmetic needs numbers, not", type_name(t));
    }
    if (op == '/' || op == '%') {
        if (!b_big && (!b->proved || !b->has_range || (b->lo <= 0 && b->hi >= 0))) {
            err(c, n->b, "this divisor is not proved to be non-zero|test it first, like if (d != 0)", NULL);
        }
        value_of_type(out, t, a->proved);
        if (!b_big && a->proved && a->has_range && a->lo >= 0 && b->lo > 0) {
            out->has_range = 1;
            out->lo = op == '/' ? a->lo / b->hi : 0;
            out->hi = op == '/' ? a->hi / b->lo : (a->hi < b->hi - 1 ? a->hi : b->hi - 1);
        }
        return;
    }
    {
        int64_t lo;
        int64_t hi;
        int64_t tlo = 0;
        int64_t thi = I64_MAX;
        int known = a->proved && b->proved && a->has_range && b->has_range && range_op(op, a, b, &lo, &hi);
        if (!type_limits(t, &tlo, &thi)) {
            tlo = 0;
            thi = I64_MAX - 1;
        }
        if (known && lo >= tlo && hi <= thi) {
            value_of_type(out, t, 1);
            out->has_range = 1;
            out->lo = lo;
            out->hi = hi;
        } else if (is_unsigned(t) && !t->modulo && !c->wrapping) {
            err(c, n, "this could wrap past the ends of|prove it fits first, like if (x < 100), or declare it modulo if it is meant to wrap", type_name(t));
        } else {
            value_of_type(out, t, 0);
        }
    }
}

/* check_binary
 *
 *   static void check_binary(Checker *c, Node *n, Value *out);
 *
 * Checks a binary operator: arithmetic, a comparison, and or or. The right side of and is checked knowing the left side held, so i < n
 * and a[i] == 0 works, and the same for or knowing it did not.
 *
 * Parameters
 *   c   - the checker
 *   n   - the N_BINARY
 *   out - receives the result
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error for and or or on anything but bool, or a comparison of unproved values or of different types. See check_arith.
 */
static void check_binary(Checker *c, Node *n, Value *out)
{
    const char *op = n->text;
    Value a;
    Value b;
    int is_and = strcmp(op, "and") == 0 || strcmp(op, "&") == 0;
    int is_or = strcmp(op, "or") == 0 || strcmp(op, "|") == 0;
    check_expr(c, n->a, &a);
    if (is_and || is_or) {
        Var saved[MAX_VARS];
        int count = c->var_count;
        if (a.type->kind != TY_BOOL) {
            err(c, n->a, "and and or need bool, not", type_name(a.type));
        }
        memcpy(saved, c->vars, (size_t)count * sizeof(Var));
        learn(c, n->a, is_and);
        check_expr(c, n->b, &b);
        /* What the first side taught held only for the second, but what the second side's calls changed stays changed. */
        memcpy(c->vars, saved, (size_t)count * sizeof(Var));
        forget_effects(c, n->b);
        if (b.type->kind != TY_BOOL) {
            err(c, n->b, "and and or need bool, not", type_name(b.type));
        }
        value_of_type(out, &T_BOOL, 1);
        n->type = &T_BOOL;
        return;
    }
    check_expr(c, n->b, &b);
    if (strcmp(op, "==") == 0 || strcmp(op, "!=") == 0 || strcmp(op, "<") == 0 || strcmp(op, "<=") == 0
        || strcmp(op, ">") == 0 || strcmp(op, ">=") == 0) {
        require_proved(c, n->a, &a, "in a comparison");
        require_proved(c, n->b, &b, "in a comparison");
        if (a.type->kind == TY_LITERAL && b.type->kind == TY_LITERAL) {
            value_of_type(out, &T_BOOL, 1);
            n->a->type = &T_I64;
            n->b->type = &T_I64;
            n->type = &T_BOOL;
            return;
        }
        a.type = plain(a.type);
        b.type = plain(b.type);
        if (a.type->kind == TY_LITERAL || a.type->kind == TY_FLOAT_LITERAL) {
            adopt(c, n->a, &a, b.type);
            n->a->type = b.type;
        } else {
            adopt(c, n->b, &b, a.type);
            n->b->type = a.type;
        }
        if (a.type->kind == TY_STRUCT || a.type->kind == TY_ARRAY || a.type->kind == TY_PTR) {
            err(c, n, "this cannot be compared:", type_name(a.type));
        }
        if (a.type->kind == TY_BOOL && strcmp(op, "==") != 0 && strcmp(op, "!=") != 0) {
            err(c, n, "bool has only == and !=", NULL);
        }
        value_of_type(out, &T_BOOL, 1);
        n->type = &T_BOOL;
        return;
    }
    check_arith(c, n, &a, &b, out);
}

/* check_cast
 *
 *   static void check_cast(Checker *c, Node *n, Value *out);
 *
 * Checks value as type. To an unsigned type it keeps the low bits. To a signed type, a value that does not fit gives Undefined, so the
 * result is proved only if the range shows it fits.
 *
 * Parameters
 *   c   - the checker
 *   n   - the N_CAST
 *   out - receives the result
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error for anything but numbers, or a value that could be Undefined going to an unsigned type, which could not hold it.
 */
static void check_cast(Checker *c, Node *n, Value *out)
{
    Value v;
    Type *to = type_of(c, n->b);
    int64_t lo;
    int64_t hi;
    check_expr(c, n->a, &v);
    if ((!is_integer(to) && to->kind != TY_F64)
        || (!is_integer(v.type) && v.type->kind != TY_F64 && v.type->kind != TY_LITERAL && v.type->kind != TY_FLOAT_LITERAL)) {
        err(c, n, "as only converts between numbers, not to", type_name(to));
    }
    if (is_unsigned(to) || to->kind == TY_F64) {
        require_proved(c, n->a, &v, "in a conversion to a type that cannot hold Undefined");
    }
    n->type = to;
    if (v.type->kind == TY_LITERAL) {
        n->a->type = &T_I64;
    }
    if (is_signed(to)) {
        type_limits(to, &lo, &hi);
        value_of_type(out, to, v.proved && v.has_range && v.lo >= lo && v.hi <= hi);
        if (out->proved && v.has_range) {
            out->has_range = 1;
            out->lo = v.lo;
            out->hi = v.hi;
        }
        return;
    }
    value_of_type(out, to, 1);
    if (is_unsigned(to) && v.has_range && v.lo >= 0 && (to->kind == TY_U64 || (type_limits(to, &lo, &hi) && v.hi <= hi))) {
        out->has_range = 1;
        out->lo = v.lo;
        out->hi = v.hi;
    }
}

/* is_arith
 *
 *   static int is_arith(const Node *n);
 *
 * Tests for + - * / or %.
 *
 * Parameters
 *   n - the node
 *
 * Return value
 *   1 if it is arithmetic, otherwise 0.
 */
static int is_arith(const Node *n)
{
    return n->kind == N_BINARY && n->text[1] == 0 && strchr("+-*/%", n->text[0]) != NULL;
}

/* check_expr
 *
 *   static void check_expr(Checker *c, Node *n, Value *out);
 *
 * Checks an expression, and records on it whether its value was proved, for the code generator. Wrapping, when the destination is modulo, reaches
 * through arithmetic only: an index, a call's argument or anything else inside starts again, and has to be proved.
 *
 * Parameters
 *   c   - the checker
 *   n   - the expression
 *   out - receives what is known
 *
 * Return value
 *   None. n->type and n->proved are set.
 */
static void check_expr(Checker *c, Node *n, Value *out)
{
    int saved = c->wrapping;
    if (!is_arith(n)) {
        c->wrapping = 0;
    }
    check_expr_node(c, n, out);
    c->wrapping = saved;
    n->proved = out->proved;
}

/* check_wrapping
 *
 *   static void check_wrapping(Checker *c, Node *n, Value *out, const Type *dest);
 *
 * Checks a value on its way to a destination. If the destination is modulo, the arithmetic giving the value wraps, as the expression follows its
 * destination's mode.
 *
 * Parameters
 *   c    - the checker
 *   n    - the expression
 *   out  - receives what is known
 *   dest - where it goes
 *
 * Return value
 *   None.
 */
static void check_wrapping(Checker *c, Node *n, Value *out, const Type *dest)
{
    int saved = c->wrapping;
    c->wrapping = dest->modulo;
    check_expr(c, n, out);
    c->wrapping = saved;
}

/* check_expr_node
 *
 *   static void check_expr_node(Checker *c, Node *n, Value *out);
 *
 * Checks an expression, and works out what is known about its value.
 *
 * Parameters
 *   c   - the checker
 *   n   - the expression
 *   out - receives what is known
 *
 * Return value
 *   None. n->type is set.
 *
 * Errors
 *   A compile error for an unknown name, a variable read before it has a value, or anything the functions it calls refuse.
 */
static void check_expr_node(Checker *c, Node *n, Value *out)
{
    Value v;
    memset(out, 0, sizeof(Value));
    switch (n->kind) {
    case N_INT: case N_CHAR:
        out->type = &T_LITERAL;
        out->proved = 1;
        if (n->value > (uint64_t)I64_MAX) {
            out->is_big = 1;
        } else {
            out->has_range = 1;
            out->lo = (int64_t)n->value;
            out->hi = out->lo;
        }
        n->type = &T_LITERAL;
        return;
    case N_FLOAT:
        out->type = &T_FLOAT_LITERAL;
        out->proved = 1;
        n->type = &T_F64;
        return;
    case N_STRING:
        out->type = &TYPE_STRING;
        out->proved = 1;
        n->type = &TYPE_STRING;
        return;
    case N_BOOL:
        value_of_type(out, &T_BOOL, 1);
        n->type = &T_BOOL;
        return;
    case N_UNDEFINED:
        out->type = &TYPE_UNDEFINED;
        n->type = &TYPE_UNDEFINED;
        return;
    case N_NAME: {
        Var *var = find_var(c, n->text);
        if (var == NULL) {
            char message[200];
            snprintf(message, sizeof message, "this name does not exist%s", strchr(n->text, '-') != NULL ? ":|a subtraction needs spaces around its -, like a - b" : "");
            err(c, n, message, n->text);
        }
        if (!var->has_value) {
            err(c, n, "this is used before it has a value on every path to here:|give it one where it is declared, like i64 x = 0;", n->text);
        }
        out->type = var->type;
        out->proved = var->proved;
        out->has_range = var->has_range;
        out->lo = var->lo;
        out->hi = var->hi;
        out->below = var->below;
        n->type = var->type;
        return;
    }
    case N_UNARY:
        check_expr(c, n->a, &v);
        if (strcmp(n->text, "not") == 0) {
            if (v.type->kind != TY_BOOL) {
                err(c, n->a, "not needs bool, not", type_name(v.type));
            }
            value_of_type(out, &T_BOOL, 1);
            n->type = &T_BOOL;
            return;
        }
        if (v.type->kind == TY_LITERAL) {
            if (v.is_big) {
                err(c, n, "this number does not fit in 64 bits", NULL);
            }
            *out = v;
            out->lo = -v.hi;
            out->hi = -v.lo;
            n->type = &T_LITERAL;
            return;
        }
        if (v.type->kind == TY_FLOAT_LITERAL || v.type->kind == TY_F64) {
            value_of_type(out, &T_F64, 1);
            out->type = v.type;
            n->type = &T_F64;
            return;
        }
        if (!is_signed(v.type)) {
            err(c, n, "only a signed number can be negated, not", type_name(v.type));
        }
        *out = v;
        out->type = plain(v.type);
        out->below = NULL;
        out->len_of = NULL;
        if (v.has_range) {
            out->lo = -v.hi;
            out->hi = -v.lo;
        }
        n->type = out->type;
        return;
    case N_BINARY:
        check_binary(c, n, out);
        return;
    case N_INDEX:
        check_index(c, n, out);
        return;
    case N_MEMBER:
        check_member(c, n, out);
        return;
    case N_CALL:
        check_call(c, n, out);
        return;
    case N_CAST:
        check_cast(c, n, out);
        return;
    case N_DEREF:
        check_expr(c, n->a, &v);
        if (v.type->kind != TY_PTR) {
            err(c, n->a, "only a pointer can be followed, not", type_name(v.type));
        }
        require_proved(c, n->a, &v, "as a pointer");
        value_of_type(out, v.type->elem, 0);
        n->type = v.type->elem;
        return;
    case N_ADDR: {
        const char *root = root_name(n->a);
        Var *owner = root != NULL ? find_var(c, root) : NULL;
        if (n->a->kind != N_NAME && n->a->kind != N_INDEX && n->a->kind != N_MEMBER) {
            err(c, n->a, "only something with a place in memory has an address", NULL);
        }
        if (owner == NULL || !owner->is_global) {
            err(c, n->a, "only a global's address can be taken, as a local's would outlive it: use read or edit, not", root != NULL ? root : "this");
        }
        check_expr(c, n->a, &v);
        {
            const Node *w;
            for (w = n->a; w->kind == N_INDEX || w->kind == N_MEMBER; w = w->a) {
                if (w->a->type->kind == TY_PTR) {
                    err(c, w, "only a global's own address can be taken, and this is through a pointer, whose target could be freed", NULL);
                }
            }
        }
        out->type = new_type(TY_PTR, v.type, 0, NULL);
        out->proved = 1;
        n->type = out->type;
        return;
    }
    case N_ALLOC: {
        Type *elem = type_of(c, n->a);
        if (!zero_fits(elem)) {
            err(c, n->a, "alloc gives cleared memory, and this range leaves 0 out:|start the range at or below 0", NULL);
        }
        check_expr(c, n->b, &v);
        if (v.type->kind != TY_LITERAL && !is_integer(v.type)) {
            err(c, n->b, "alloc's count has to be an integer, not", type_name(v.type));
        }
        require_proved(c, n->b, &v, "as alloc's count");
        if (v.type->kind == TY_LITERAL) {
            n->b->type = &T_I64;
        }
        value_of_type(out, new_type(TY_PTR, new_type(TY_ARRAY, elem, -1, NULL), 0, NULL), 0);
        n->type = out->type;
        return;
    }
    case N_IS_UNDEFINED:
        check_expr(c, n->a, &v);
        if (!can_be_undefined(v.type)) {
            err(c, n->a, "this can never be Undefined, as its type cannot hold it:", type_name(v.type));
        }
        value_of_type(out, &T_BOOL, 1);
        n->type = &T_BOOL;
        return;
    case N_IN: {
        Value from;
        Value to;
        check_expr(c, n->a, &v);
        require_proved(c, n->a, &v, "in a range test");
        check_expr(c, n->b, &from);
        check_expr(c, n->c, &to);
        require_proved(c, n->b, &from, "in a range test");
        require_proved(c, n->c, &to, "in a range test");
        if (v.type->kind != TY_LITERAL && !is_integer(v.type)) {
            err(c, n->a, "a range test needs an integer, not", type_name(v.type));
        }
        value_of_type(out, &T_BOOL, 1);
        n->type = &T_BOOL;
        return;
    }
    default:
        err(c, n, "this is not an expression", NULL);
    }
}

/* check_block
 *
 *   static void check_block(Checker *c, Node *block);
 *
 * Checks statements in their own scope, whose variables end with it.
 *
 * Parameters
 *   c     - the checker
 *   block - the N_BLOCK
 *
 * Return value
 *   None.
 */
static void check_block(Checker *c, Node *block)
{
    int count = c->var_count;
    Node *s;
    for (s = block->a; s != NULL; s = s->next) {
        check_statement(c, s);
    }
    c->var_count = count;
}

/* check_handled_value
 *
 *   static void check_handled_value(Checker *c, Node *stmt, Value *v, Type *want);
 *
 * Checks the value being given to a declaration or an assignment, with any else or skip after it. Either of those proves it. An array or a struct can
 * be given 0, which clears all of it.
 *
 * Parameters
 *   c    - the checker
 *   stmt - the N_VAR or N_ASSIGN, whose b is the value, c the else block and flag the skip
 *   v    - receives the value
 *   want - the type it has to be
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error if the type cannot hold Undefined, an else block can fall through, or skip is used in a function that cannot
 *   return Undefined.
 */
static void check_handled_value(Checker *c, Node *stmt, Value *v, Type *want)
{
    check_wrapping(c, stmt->b, v, want);
    if ((want->kind == TY_ARRAY || want->kind == TY_STRUCT) && stmt->b->kind == N_INT && stmt->b->value == 0) {
        value_of_type(v, want, 1);
        stmt->b->type = want;
        return;
    }
    adopt(c, stmt->b, v, want);
    if (stmt->b->type != NULL && (stmt->b->type->kind == TY_LITERAL || stmt->b->type->kind == TY_UNDEFINED)) {
        stmt->b->type = want;
    }
    if (stmt->c != NULL || stmt->flag) {
        if (!can_be_undefined(want)) {
            err(c, stmt->b, "this can never be Undefined, so there is nothing to handle:", type_name(want));
        }
        if (stmt->c != NULL) {
            Var *saved = malloc(sizeof(Var) * MAX_VARS);
            int count = c->var_count;
            if (saved == NULL) {
                fprintf(stderr, "out of memory\n");
                exit(1);
            }
            if (!ends_flow(stmt->c)) {
                err(c, stmt->c, "an else block has to leave|end it with ret, break or continue", NULL);
            }
            memcpy(saved, c->vars, (size_t)count * sizeof(Var));
            check_block(c, stmt->c);
            memcpy(c->vars, saved, (size_t)count * sizeof(Var));
            free(saved);
        } else if (!can_be_undefined(c->return_type)) {
            err(c, stmt->b, "skip gives Undefined to the caller, and this function returns", type_name(c->return_type));
        }
        v->proved = 1;
        if (!v->has_range) {
            Value d;
            value_of_type(&d, want, 1);
            v->has_range = d.has_range;
            v->lo = d.lo;
            v->hi = d.hi;
        }
    }
}

/* set_var
 *
 *   static void set_var(Checker *c, Var *var, const Value *v);
 *
 * Records what a variable now holds, and drops anything that depended on its old value.
 *
 * Parameters
 *   c   - the checker
 *   var - the variable
 *   v   - the value given to it
 *
 * Return value
 *   None.
 */
static void set_var(Checker *c, Var *var, const Value *v)
{
    int i;
    var->has_value = 1;
    var->proved = can_be_undefined(var->type) ? v->proved : 1;
    var->has_range = v->has_range;
    var->lo = v->lo;
    var->hi = v->hi;
    var->below = v->below;
    for (i = 0; i < c->var_count; i = i + 1) {
        if (c->vars[i].below != NULL && strcmp(c->vars[i].below, var->name) == 0) {
            c->vars[i].below = NULL;
        }
    }
}

/* check_assign
 *
 *   static void check_assign(Checker *c, Node *n);
 *
 * Checks an assignment.
 *
 * Parameters
 *   c - the checker
 *   n - the N_ASSIGN
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error if the target is not something that can be assigned, or it is read-only. See check_handled_value.
 */
static void check_assign(Checker *c, Node *n)
{
    Value target;
    Value v;
    const char *root;
    Var *owner;
    if (n->a->kind != N_NAME && n->a->kind != N_INDEX && n->a->kind != N_MEMBER && n->a->kind != N_DEREF) {
        err(c, n->a, "this cannot be assigned to", NULL);
    }
    root = root_name(n->a);
    owner = root != NULL ? find_var(c, root) : NULL;
    if (n->a->kind == N_NAME && owner != NULL) {
        target.type = owner->type;
        n->a->type = owner->type;
    } else {
        check_expr(c, n->a, &target);
    }
    if (owner != NULL && owner->read_only) {
        err(c, n->a, "this is read-only here", root);
    }
    if (through_pointer(n->a) && expr_may_free(c, n->b)) {
        err(c, n->b, "working out this value could free what the pointer points at|work it out first, into a variable of its own", NULL);
    }
    check_handled_value(c, n, &v, target.type);
    if (n->a->kind == N_NAME && owner != NULL) {
        set_var(c, owner, &v);
    }
}

/* check_step
 *
 *   static void check_step(Checker *c, Node *n);
 *
 * Checks ++ or -- on something, outside the update of a loop the compiler recognises. On a signed number the result may be Undefined, so it
 * is not proved afterwards unless the range shows it cannot overflow. An unsigned number wraps.
 *
 * Parameters
 *   c - the checker
 *   n - the N_STEP
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error for anything but an integer, something read-only, or a range type that could step outside its range.
 */
static void check_step(Checker *c, Node *n)
{
    Value v;
    Value one;
    const char *root = root_name(n->a);
    Var *owner = root != NULL ? find_var(c, root) : NULL;
    int64_t lo;
    int64_t hi;
    check_expr(c, n->a, &v);
    if (!is_integer(v.type)) {
        err(c, n->a, "++ and -- need an integer, not", type_name(v.type));
    }
    if (owner != NULL && owner->read_only) {
        err(c, n->a, "this is read-only here", root);
    }
    memset(&one, 0, sizeof(Value));
    one.has_range = 1;
    one.lo = 1;
    one.hi = 1;
    if (v.proved && v.has_range && range_op(n->text[0], &v, &one, &lo, &hi)) {
        int64_t tlo = 0;
        int64_t thi = I64_MAX;
        /* u64 has no limit the checker can hold, so it counts as fitting up to 2^63 - 1, which is inside it. */
        type_limits(v.type, &tlo, &thi);
        if (lo >= tlo && hi <= thi) {
            /* Proved to stay in range, which the code generator uses to leave the checks out. */
            n->proved = 1;
            if (n->a->kind == N_NAME && owner != NULL) {
                owner->lo = lo;
                owner->hi = hi;
                owner->below = NULL;
            }
            return;
        }
    }
    if (v.type->has_range) {
        static char message[200];   /* static for the reason in adopt */
        snprintf(message, sizeof message, "this could step outside %s|test it first, like if (x %s %lld)", type_name(v.type),
                 n->text[0] == '+' ? "<" : ">", (long long)(n->text[0] == '+' ? v.type->hi : v.type->lo));
        err(c, n->a, message, NULL);
    }
    if (is_unsigned(v.type) && !v.type->modulo) {
        err(c, n->a, "this could wrap past the ends of|prove it fits first, like if (x < 100), or declare it modulo if it is meant to wrap", type_name(v.type));
    }
    if (n->a->kind == N_NAME && owner != NULL) {
        forget_var(owner);
    }
}

/* check_if
 *
 *   static void check_if(Checker *c, Node *n);
 *
 * Checks an if. What the condition says holds inside each branch. Afterwards only what neither branch changed is kept, and if a branch always
 * leaves, what must be true to get past it holds from there on, which is how if (x is Undefined) { ret 1; } proves x. A variable has a value afterwards
 * only if every way past the if gave it one.
 *
 * Parameters
 *   c - the checker
 *   n - the N_IF
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error if the condition is not bool.
 */
static void check_if(Checker *c, Node *n)
{
    Value cond;
    Var *saved = malloc(sizeof(Var) * MAX_VARS);
    int count;
    int i;
    int *then_vals;
    int *else_vals;
    if (saved == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    check_expr(c, n->a, &cond);
    if (cond.type->kind != TY_BOOL) {
        err(c, n->a, "a condition has to be bool, not", type_name(cond.type));
    }
    count = c->var_count;
    then_vals = malloc(sizeof(int) * (size_t)(count + 1));
    else_vals = malloc(sizeof(int) * (size_t)(count + 1));
    if (then_vals == NULL || else_vals == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    memcpy(saved, c->vars, (size_t)count * sizeof(Var));
    learn(c, n->a, 1);
    check_block(c, n->b);
    for (i = 0; i < count; i = i + 1) {
        then_vals[i] = c->vars[i].has_value || ends_flow(n->b);
        else_vals[i] = saved[i].has_value;
    }
    memcpy(c->vars, saved, (size_t)count * sizeof(Var));
    if (n->c != NULL) {
        learn(c, n->a, 0);
        check_statement(c, n->c);
        if (ends_flow(n->b)) {
            /* Only the else goes on from here, so what is known at its end is what is known now. */
            for (i = 0; i < count; i = i + 1) {
                c->vars[i].has_value = c->vars[i].has_value || ends_flow(n->c);
            }
            free(then_vals);
            free(else_vals);
            free(saved);
            return;
        }
        for (i = 0; i < count; i = i + 1) {
            else_vals[i] = c->vars[i].has_value || ends_flow(n->c);
        }
        memcpy(c->vars, saved, (size_t)count * sizeof(Var));
    }
    /* The condition is learnt before anything the branch that goes on may have changed is forgotten. */
    if (ends_flow(n->b)) {
        learn(c, n->a, 0);
    } else if (ends_flow(n->c)) {
        learn(c, n->a, 1);
        forget_effects(c, n->b);
    } else {
        forget_written(c, n);
    }
    /* A variable has a value afterwards only if every way past the if gave it one. */
    for (i = 0; i < count; i = i + 1) {
        c->vars[i].has_value = saved[i].has_value || (then_vals[i] && else_vals[i]);
    }
    free(then_vals);
    free(else_vals);
    free(saved);
}

/* step_direction
 *
 *   static int step_direction(const Node *update, const char *name);
 *
 * Recognises a loop's update: i++, ++i, i--, --i, i = i + 1 or i = i - 1.
 *
 * Parameters
 *   update - the update, or NULL
 *   name   - the counter's name
 *
 * Return value
 *   1 if it counts up by one, -1 if it counts down by one, and 0 for anything else.
 */
static int step_direction(const Node *update, const char *name)
{
    if (update == NULL) {
        return 0;
    }
    if (update->kind == N_STEP && update->a->kind == N_NAME && strcmp(update->a->text, name) == 0) {
        return update->text[0] == '+' ? 1 : -1;
    }
    if (update->kind == N_ASSIGN && update->a->kind == N_NAME && strcmp(update->a->text, name) == 0
        && update->b->kind == N_BINARY && update->b->a->kind == N_NAME && strcmp(update->b->a->text, name) == 0
        && update->b->b->kind == N_INT && update->b->b->value == 1) {
        if (strcmp(update->b->text, "+") == 0) {
            return 1;
        }
        if (strcmp(update->b->text, "-") == 0) {
            return -1;
        }
    }
    return 0;
}

/* recognise_loop
 *
 *   static int recognise_loop(Checker *c, Node *n);
 *
 * Recognises the shape the compiler can prove things about: a counter declared in the for, compared against its limit, stepped by one, and not
 * changed in the body, whose limit stops it before it steps past the last value of its type. If it is, the counter is given its range for the
 * whole of the body.
 *
 * Parameters
 *   c - the checker, with the counter already declared by checking the first statement
 *   n - the N_FOR
 *
 * Return value
 *   1 if it was recognised, otherwise 0.
 *
 * Example
 *   for (i64 i = 0; i < n; i++) and for (i64 i = n - 1; i >= 0; i--).
 */
static int recognise_loop(Checker *c, Node *n)
{
    const char *name;
    Var *var;
    int dir;
    const char *op;
    Value limit;
    int64_t start_lo;
    int64_t start_hi;
    int64_t tlo;
    int64_t thi;
    if (n->a == NULL || n->a->kind != N_VAR || n->b == NULL || n->b->kind != N_BINARY) {
        return 0;
    }
    name = n->a->text;
    var = find_var(c, name);
    if (var == NULL || !is_integer(var->type) || !var->proved || !var->has_range) {
        return 0;
    }
    if (n->b->a->kind != N_NAME || strcmp(n->b->a->text, name) != 0) {
        return 0;
    }
    dir = step_direction(n->c, name);
    op = n->b->text;
    if (dir == 0 || writes_var(c, n->d, name)) {
        return 0;
    }
    if (!((dir == 1 && (strcmp(op, "<") == 0 || strcmp(op, "<=") == 0))
          || (dir == -1 && (strcmp(op, ">") == 0 || strcmp(op, ">=") == 0)))) {
        return 0;
    }
    check_expr(c, n->b->b, &limit);
    if (!limit.proved) {
        return 0;
    }
    start_lo = var->lo;
    start_hi = var->hi;
    /* Stepping past the type's last value wraps or gives Undefined, and the condition cannot catch it. */
    if (limit.has_range && type_limits(var->type, &tlo, &thi)
        && ((strcmp(op, "<=") == 0 && limit.hi >= thi) || (strcmp(op, ">=") == 0 && limit.lo <= tlo))) {
        return 0;
    }
    if (var->type->kind == TY_U64 && strcmp(op, ">=") == 0 && limit.has_range && limit.lo <= 0) {
        return 0;
    }
    if (dir == 1) {
        if (strcmp(op, "<") == 0 && limit.len_of != NULL) {
            var->below = limit.len_of;
            var->lo = start_lo;
            var->hi = I64_MAX;
            return 1;
        }
        if (!limit.has_range) {
            return 0;
        }
        var->hi = strcmp(op, "<") == 0 ? limit.hi - 1 : limit.hi;
        var->lo = start_lo;
    } else {
        if (!limit.has_range) {
            return 0;
        }
        var->lo = strcmp(op, ">") == 0 ? limit.lo + 1 : limit.lo;
        var->hi = start_hi;
    }
    return 1;
}

/* check_for
 *
 *   static void check_for(Checker *c, Node *n);
 *
 * Checks a C-style for. A loop of the recognised shape proves its counter throughout. Any other is allowed, and proves nothing about what it writes.
 *
 * Parameters
 *   c - the checker
 *   n - the N_FOR
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error if the condition is not bool.
 */
static void check_for(Checker *c, Node *n)
{
    int count = c->var_count;
    Value cond;
    int recognised;
    if (n->a != NULL) {
        check_statement(c, n->a);
    }
    forget_written(c, n);
    recognised = 0;
    if (n->a != NULL && n->a->kind == N_VAR) {
        Value start;
        Var *var;
        var = find_var(c, n->a->text);
        if (n->a->b != NULL) {
            check_expr(c, n->a->b, &start);
        }
        if (n->a->b != NULL && var != NULL && start.proved && start.has_range) {
            var->proved = 1;
            var->has_range = 1;
            var->lo = start.lo;
            var->hi = start.hi;
            recognised = recognise_loop(c, n);
            if (!recognised) {
                forget_var(var);
            }
        }
    }
    if (n->b != NULL) {
        check_expr(c, n->b, &cond);
        if (cond.type->kind != TY_BOOL) {
            err(c, n->b, "a condition has to be bool, not", type_name(cond.type));
        }
    }
    {
        Var *saved = malloc(sizeof(Var) * MAX_VARS);
        int inner = c->var_count;
        if (saved == NULL) {
            fprintf(stderr, "out of memory\n");
            exit(1);
        }
        memcpy(saved, c->vars, (size_t)inner * sizeof(Var));
        if (n->b != NULL && !recognised) {
            learn(c, n->b, 1);
        }
        c->loop_depth = c->loop_depth + 1;
        check_block(c, n->d);
        c->loop_depth = c->loop_depth - 1;
        memcpy(c->vars, saved, (size_t)inner * sizeof(Var));
        free(saved);
    }
    if (n->c != NULL) {
        check_statement(c, n->c);
    }
    c->var_count = count;
    forget_written(c, n);
}

/* check_statement
 *
 *   static void check_statement(Checker *c, Node *n);
 *
 * Checks one statement.
 *
 * Parameters
 *   c - the checker
 *   n - the statement
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error for break or continue outside a loop, a return of the wrong type, or anything the functions it calls refuse.
 */
static void check_statement(Checker *c, Node *n)
{
    Value v;
    switch (n->kind) {
    case N_BLOCK:
        check_block(c, n);
        return;
    case N_IF:
        check_if(c, n);
        return;
    case N_FOR:
        check_for(c, n);
        return;
    case N_WHILE:
        forget_written(c, n);
        check_expr(c, n->a, &v);
        if (v.type->kind != TY_BOOL) {
            err(c, n->a, "a condition has to be bool, not", type_name(v.type));
        }
        {
            Var *saved = malloc(sizeof(Var) * MAX_VARS);
            int count = c->var_count;
            if (saved == NULL) {
                fprintf(stderr, "out of memory\n");
                exit(1);
            }
            memcpy(saved, c->vars, (size_t)count * sizeof(Var));
            learn(c, n->a, 1);
            c->loop_depth = c->loop_depth + 1;
            check_block(c, n->b);
            c->loop_depth = c->loop_depth - 1;
            memcpy(c->vars, saved, (size_t)count * sizeof(Var));
            free(saved);
        }
        forget_written(c, n);
        return;
    case N_RETURN:
        if (n->a == NULL) {
            if (c->return_type->kind != TY_VOID) {
                err(c, n, "this function has to return", type_name(c->return_type));
            }
            return;
        }
        if (c->return_type->kind == TY_VOID) {
            err(c, n->a, "this function returns nothing", NULL);
        }
        check_wrapping(c, n->a, &v, c->return_type);
        adopt(c, n->a, &v, c->return_type);
        if (n->a->type == &T_LITERAL || n->a->type == &TYPE_UNDEFINED) {
            n->a->type = c->return_type;
        }
        return;
    case N_BREAK:
    case N_CONTINUE:
        if (c->loop_depth == 0) {
            err(c, n, "this is not inside a loop", NULL);
        }
        return;
    case N_VAR: {
        Type *t = type_of(c, n->a);
        Var *var;
        n->type = t;
        if (n->b != NULL) {
            check_handled_value(c, n, &v, t);
            var = add_var(c, n, n->text, t);
            set_var(c, var, &v);
            return;
        }
        /* No value yet, so reading it is a compile error until every path has written one. */
        var = add_var(c, n, n->text, t);
        forget_var(var);
        var->has_value = 0;
        return;
    }
    case N_ASSIGN:
        check_assign(c, n);
        return;
    case N_STEP:
        check_step(c, n);
        return;
    case N_EXPR:
        check_expr(c, n->a, &v);
        return;
    default:
        err(c, n, "this is not a statement", NULL);
    }
}

/* check_function
 *
 *   static void check_function(Checker *c, Node *f);
 *
 * Checks a function's body. Its parameters start with nothing proved, since a signature says nothing about Undefined. An unsigned parameter still
 * has its type's range.
 *
 * Parameters
 *   c - the checker
 *   f - the N_FUNC
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error if it can reach its end without returning a value it has to return.
 */
static void check_function(Checker *c, Node *f)
{
    int count = c->var_count;
    Node *p;
    c->function = f;
    c->return_type = f->a->type;
    c->loop_depth = 0;
    /* Anything may have run before this function, so nothing is known about the globals. */
    after_call(c);
    for (p = f->b; p != NULL; p = p->next) {
        Var *v = add_var(c, p, p->text, p->type);
        forget_var(v);
        v->read_only = p->flag == PASS_READ;
    }
    check_block(c, f->c);
    if (f->a->type->kind != TY_VOID && !ends_flow(f->c)) {
        err(c, f, "this function can reach its end without returning a value:|end every path with ret", f->text);
    }
    c->var_count = count;
}

/* declare_items
 *
 *   static void declare_items(Checker *c);
 *
 * Works out the type of every top-level declaration, so that functions can call each other in any order.
 *
 * Parameters
 *   c - the checker
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error for two declarations with the same name, a struct holding itself by value, a host capability used twice, or a
 *   global whose initial value is not a constant.
 */
static void declare_items(Checker *c)
{
    Node *n;
    for (n = c->program->a; n != NULL; n = n->next) {
        const Node *m;
        for (m = c->program->a; m != n; m = m->next) {
            if (strcmp(m->text, n->text) == 0) {
                err(c, n, "this name is already taken", n->text);
            }
            if (n->kind == N_HOST && m->kind == N_HOST && n->value == m->value) {
                err(c, n, "this capability is already used by", m->text);
            }
        }
    }
    for (n = c->program->a; n != NULL; n = n->next) {
        if (n->kind == N_STRUCT) {
            Node *f;
            for (f = n->a; f != NULL; f = f->next) {
                Node *g;
                f->type = type_of(c, f->a);
                if (!zero_fits(f->type)) {
                    err(c, f, "a struct's fields start at 0, and this range leaves 0 out:|start the range at or below 0", f->text);
                }
                if (f->type->kind == TY_STRUCT && f->type->def == n) {
                    err(c, f, "a struct cannot hold itself by value:|hold a pointer to it instead, like Node *next;", n->text);
                }
                for (g = n->a; g != f; g = g->next) {
                    if (strcmp(g->text, f->text) == 0) {
                        err(c, f, "this field already exists", f->text);
                    }
                }
            }
        }
    }
    for (n = c->program->a; n != NULL; n = n->next) {
        if (n->kind == N_FUNC || n->kind == N_HOST) {
            Node *p;
            n->a->type = type_of(c, n->a);
            for (p = n->b; p != NULL; p = p->next) {
                p->type = type_of(c, p->a);
                if (n->kind == N_HOST && type_has_range(p->type)) {
                    err(c, p, "a host's parameters cannot have a range, as the host is outside what is proved:|give the host the plain type", p->text);
                }
            }
            if (n->kind == N_HOST && type_has_range(n->a->type)) {
                err(c, n->a, "a host's result cannot have a range, as the host is outside what is proved:|test what it gives instead", NULL);
            }
        } else if (n->kind == N_GVAR) {
            Var *v;
            Value init;
            n->type = type_of(c, n->a);
            if (n->b == NULL && !zero_fits(n->type)) {
                err(c, n, "a global with no initial value starts at 0, and this range leaves 0 out:|give it one, like = 1", n->text);
            }
            v = add_var(c, n, n->text, n->type);
            v->is_global = 1;
            forget_var(v);
            if (n->b != NULL) {
                check_expr(c, n->b, &init);
                if (init.type->kind != TY_LITERAL && init.type->kind != TY_FLOAT_LITERAL && init.type->kind != TY_BOOL) {
                    err(c, n->b, "a global's initial value has to be a constant", NULL);
                }
                if (init.type->kind == TY_BOOL) {
                    if (n->type->kind != TY_BOOL) {
                        err(c, n->b, "this is a bool, and the global is", type_name(n->type));
                    }
                } else {
                    adopt(c, n->b, &init, n->type);
                }
                n->b->type = n->type;
            }
        }
    }
}

/* visit_calls
 *
 *   static void visit_calls(Checker *c, const Node *n, int *state);
 *
 * Follows every call in some code, for find_recursion.
 *
 * Parameters
 *   c     - the checker
 *   n     - the code, and everything after it in its list if n is in one
 *   state - per function, by index: 0 not seen, 1 being followed, 2 done
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error for a call to a function that is still being followed, as that is a cycle.
 */
static void visit_calls(Checker *c, const Node *n, int *state)
{
    for (; n != NULL; n = n->next) {
        if (n->kind == N_CALL) {
            Node *def = find_item(c, N_FUNC, n->text);
            if (def != NULL) {
                if (state[def->value] == 1) {
                    err(c, n, "this call can lead back to itself, and MicroFahr proves its stack fits, so recursion is refused:|rewrite it as a loop", n->text);
                }
                if (state[def->value] == 0) {
                    state[def->value] = 1;
                    visit_calls(c, def->c, state);
                    state[def->value] = 2;
                }
            }
        }
        visit_calls(c, n->a, state);
        visit_calls(c, n->b, state);
        visit_calls(c, n->c, state);
        visit_calls(c, n->d, state);
    }
}

/* find_recursion
 *
 *   static void find_recursion(Checker *c);
 *
 * Refuses any cycle of calls, direct or through other functions. Without recursion, the deepest the calls can go is known, and with it the stack a
 * program needs, so it can never run out. Every file is compiled together and there are no function pointers, so every call is seen.
 *
 * Parameters
 *   c - the checker
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error at a call that closes a cycle.
 */
static void find_recursion(Checker *c)
{
    Node *f;
    int count = 0;
    int *state;
    for (f = c->program->a; f != NULL; f = f->next) {
        if (f->kind == N_FUNC) {
            f->value = (uint64_t)count;
            count = count + 1;
        }
    }
    state = calloc((size_t)count + 1, sizeof(int));
    if (state == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    for (f = c->program->a; f != NULL; f = f->next) {
        if (f->kind == N_FUNC && state[f->value] == 0) {
            state[f->value] = 1;
            visit_calls(c, f->c, state);
            state[f->value] = 2;
        }
    }
    free(state);
}

/* check_program
 *
 *   void check_program(Node *program);
 *
 * Checks a whole program, and records every expression's type in the tree, for code generation.
 *
 * Parameters
 *   program - the N_PROGRAM from parse_program
 *
 * Return value
 *   None. It returns only if the program is valid.
 *
 * Errors
 *   A compile error for anything invalid, and for a program with no i64 main() taking no arguments.
 *
 * Example
 *   Node *tree = parse_program(&tokens);
 *   check_program(tree);
 */
void check_program(Node *program)
{
    static Checker c;
    Node *n;
    Node *main_fn;
    c.program = program;
    c.var_count = 0;
    declare_items(&c);
    find_freeing_functions(&c);
    main_fn = find_item(&c, N_FUNC, "main");
    if (main_fn == NULL) {
        err(&c, program, "a program needs a main function|add i64 main() { ret 0; }", NULL);
    }
    if (main_fn->a->type->kind != TY_I64 || main_fn->b != NULL) {
        err(&c, main_fn, "main has to be i64 main(), taking nothing", NULL);
    }
    for (n = program->a; n != NULL; n = n->next) {
        if (n->kind == N_FUNC) {
            check_function(&c, n);
        }
    }
    find_recursion(&c);
}
