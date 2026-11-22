/* The parser: tokens in, a syntax tree out. It checks shape only. Whether a program makes sense, such as
   whether a name exists or an index is proved in range, is for the next pass. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ast.h"

#define MAX_STRUCTS 256

typedef struct {
    const Token *t;
    const char *structs[MAX_STRUCTS];
    int struct_count;
    int seen_global;
} Parser;

static Node *parse_expr(Parser *ps);
static Node *parse_type(Parser *ps, int allow_unsized, int allow_pointer);
static Node *parse_block(Parser *ps);
static Node *parse_statement(Parser *ps);

/* fail
 *
 *   static void fail(const Parser *ps, const char *message);
 *
 * Reports a compile error at the current token.
 *
 * Parameters
 *   ps      - the parser
 *   message - what is wrong
 *
 * Return value
 *   Does not return.
 */
static void fail(const Parser *ps, const char *message)
{
    mf_error(ps->t->file, ps->t->line, ps->t->col, message, ps->t->kind == T_EOF ? NULL : ps->t->text);
}

/* node
 *
 *   static Node *node(const Parser *ps, NodeKind kind);
 *
 * Makes an empty tree node at the current token's position.
 *
 * Parameters
 *   ps   - the parser
 *   kind - the kind of node
 *
 * Return value
 *   The node, with every other field zero. It lasts as long as the compiler runs.
 *
 * Errors
 *   Exits with status 1 if out of memory.
 */
static Node *node(const Parser *ps, NodeKind kind)
{
    Node *n = calloc(1, sizeof(Node));
    if (n == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    n->kind = kind;
    n->line = ps->t->line;
    n->col = ps->t->col;
    n->file = ps->t->file;
    return n;
}

/* at
 *
 *   static int at(const Parser *ps, TokenKind kind);
 *
 * Tests the current token's kind, without consuming it.
 *
 * Parameters
 *   ps   - the parser
 *   kind - the kind to test for
 *
 * Return value
 *   1 if the current token is of that kind, otherwise 0.
 */
static int at(const Parser *ps, TokenKind kind)
{
    return ps->t->kind == kind;
}

/* accept
 *
 *   static int accept(Parser *ps, TokenKind kind);
 *
 * Consumes the current token if it is of the given kind.
 *
 * Parameters
 *   ps   - the parser
 *   kind - the kind to accept
 *
 * Return value
 *   1 if a token was consumed, otherwise 0.
 */
static int accept(Parser *ps, TokenKind kind)
{
    if (ps->t->kind == kind) {
        ps->t = ps->t + 1;
        return 1;
    }
    return 0;
}

/* expect
 *
 *   static const Token *expect(Parser *ps, TokenKind kind);
 *
 * Consumes a token that has to be of the given kind.
 *
 * Parameters
 *   ps   - the parser
 *   kind - the kind required
 *
 * Return value
 *   The token.
 *
 * Errors
 *   A compile error if the current token is anything else, saying what was expected. Declaring a name that a
 *   label has taken ends up here, and the error says that is what happened.
 */
static const Token *expect(Parser *ps, TokenKind kind)
{
    const Token *t = ps->t;
    if (kind == T_NAME && t->label != NULL) {
        mf_error(t->file, t->line, t->col, "this name is taken by a label", t->label);
    }
    if (t->kind == T_INC || t->kind == T_DEC) {
        fail(ps, "++ and -- are whole statements, and cannot be part of an expression:");
    }
    if (t->kind != kind) {
        char message[64];
        snprintf(message, sizeof message, "expected %s here, not", token_name(kind));
        fail(ps, message);
    }
    ps->t = ps->t + 1;
    return t;
}

/* is_struct
 *
 *   static int is_struct(const Parser *ps, const char *name);
 *
 * Tests whether a name is a struct declared earlier in the file. A statement needs this to tell a
 * declaration, Point[3] p, from an assignment, a[3] = p.
 *
 * Parameters
 *   ps   - the parser
 *   name - the name
 *
 * Return value
 *   1 if it names a struct, otherwise 0.
 */
static int is_struct(const Parser *ps, const char *name)
{
    int i;
    for (i = 0; i < ps->struct_count; i = i + 1) {
        if (strcmp(ps->structs[i], name) == 0) {
            return 1;
        }
    }
    return 0;
}

/* at_type
 *
 *   static int at_type(const Parser *ps);
 *
 * Tests whether a type starts at the current token, including one marked modulo.
 *
 * Parameters
 *   ps - the parser
 *
 * Return value
 *   1 for a built-in type or the name of a struct, otherwise 0.
 */
static int at_type(const Parser *ps)
{
    return at(ps, T_TYPE) || at(ps, T_MODULO) || (at(ps, T_NAME) && is_struct(ps, ps->t->text));
}

/* parse_arguments
 *
 *   static Node *parse_arguments(Parser *ps);
 *
 * Parses a call's arguments, after its opening parenthesis, up to and including the closing one.
 *
 * Parameters
 *   ps - the parser
 *
 * Return value
 *   The first argument, linked through next, or NULL if there are none.
 */
static Node *parse_arguments(Parser *ps)
{
    Node *first = NULL;
    Node **tail = &first;
    if (accept(ps, T_RPAREN)) {
        return NULL;
    }
    do {
        Node *e = parse_expr(ps);
        *tail = e;
        tail = &e->next;
    } while (accept(ps, T_COMMA));
    expect(ps, T_RPAREN);
    return first;
}

/* parse_alloc
 *
 *   static Node *parse_alloc(Parser *ps);
 *
 * Parses alloc<T>(count), which asks for room for count values of T, and gives a T[] *. It may fail, which
 * gives Undefined, and the program has to deal with that. free(p) is an ordinary call.
 *
 * Parameters
 *   ps - the parser, positioned on alloc
 *
 * Return value
 *   The N_ALLOC node.
 *
 * Example
 *   u8[] * buffer = alloc<u8>(1024) else { ret 1; };
 */
static Node *parse_alloc(Parser *ps)
{
    Node *n = node(ps, N_ALLOC);
    expect(ps, T_ALLOC);
    expect(ps, T_LT);
    n->a = parse_type(ps, 0, 1);
    expect(ps, T_GT);
    expect(ps, T_LPAREN);
    n->b = parse_expr(ps);
    expect(ps, T_RPAREN);
    return n;
}

/* parse_primary
 *
 *   static Node *parse_primary(Parser *ps);
 *
 * Parses a literal, a name, a call, or an expression in parentheses.
 *
 * Parameters
 *   ps - the parser
 *
 * Return value
 *   The node.
 *
 * Errors
 *   A compile error if no expression starts here.
 */
static Node *parse_primary(Parser *ps)
{
    Node *n;
    switch (ps->t->kind) {
    case T_INT: case T_CHAR:
        n = node(ps, ps->t->kind == T_INT ? N_INT : N_CHAR);
        n->value = ps->t->value;
        ps->t = ps->t + 1;
        return n;
    case T_FLOAT:
        n = node(ps, N_FLOAT);
        n->text = ps->t->text;
        ps->t = ps->t + 1;
        return n;
    case T_STRING:
        n = node(ps, N_STRING);
        n->text = ps->t->text;
        n->value = ps->t->value;
        ps->t = ps->t + 1;
        return n;
    case T_TRUE: case T_FALSE:
        n = node(ps, N_BOOL);
        n->value = ps->t->kind == T_TRUE;
        ps->t = ps->t + 1;
        return n;
    case T_UNDEFINED:
        n = node(ps, N_UNDEFINED);
        ps->t = ps->t + 1;
        return n;
    case T_NAME:
        n = node(ps, N_NAME);
        n->text = ps->t->text;
        ps->t = ps->t + 1;
        if (accept(ps, T_LPAREN)) {
            n->kind = N_CALL;
            n->a = parse_arguments(ps);
        }
        return n;
    case T_ALLOC:
        return parse_alloc(ps);
    case T_LPAREN:
        ps->t = ps->t + 1;
        n = parse_expr(ps);
        expect(ps, T_RPAREN);
        return n;
    default:
        fail(ps, "expected an expression here, not");
        return NULL;
    }
}

/* parse_postfix
 *
 *   static Node *parse_postfix(Parser *ps);
 *
 * Parses a primary expression followed by any number of indexes and field accesses.
 *
 * Parameters
 *   ps - the parser
 *
 * Return value
 *   The node.
 */
static Node *parse_postfix(Parser *ps)
{
    Node *e = parse_primary(ps);
    for (;;) {
        if (at(ps, T_LBRACKET)) {
            Node *n = node(ps, N_INDEX);
            ps->t = ps->t + 1;
            n->a = e;
            n->b = parse_expr(ps);
            expect(ps, T_RBRACKET);
            e = n;
        } else if (at(ps, T_DOT)) {
            Node *n = node(ps, N_MEMBER);
            ps->t = ps->t + 1;
            n->a = e;
            n->text = expect(ps, T_NAME)->text;
            e = n;
        } else {
            return e;
        }
    }
}

/* parse_unary
 *
 *   static Node *parse_unary(Parser *ps);
 *
 * Parses negation, a dereference, *p or ptr p, an address, &x or adr x, and a C-style cast, (u8)x, which means the same as x as u8. Both bind tighter than as, so -x as u8 is (-x) as u8. A parenthesis
 * opens a cast only when a built-in type comes right after it, so (x) is still a grouping.
 *
 * Parameters
 *   ps - the parser
 *
 * Return value
 *   The node.
 */
static Node *parse_unary(Parser *ps)
{
    if (at(ps, T_MINUS)) {
        Node *n = node(ps, N_UNARY);
        n->text = "-";
        ps->t = ps->t + 1;
        n->a = parse_unary(ps);
        return n;
    }
    if (at(ps, T_PTR) && ps->t[1].kind == T_TYPE) {
        fail(ps, "a pointer's type is written after what it points to, as i64 ptr p or i64 *p, so not");
    }
    if (at(ps, T_STAR) || at(ps, T_PTR) || at(ps, T_AMP) || at(ps, T_ADR)) {
        Node *n = node(ps, at(ps, T_STAR) || at(ps, T_PTR) ? N_DEREF : N_ADDR);
        ps->t = ps->t + 1;
        n->a = parse_unary(ps);
        return n;
    }
    if (at(ps, T_LPAREN) && ps->t[1].kind == T_TYPE) {
        Node *n = node(ps, N_CAST);
        ps->t = ps->t + 1;
        n->b = parse_type(ps, 0, 0);
        expect(ps, T_RPAREN);
        n->a = parse_unary(ps);
        return n;
    }
    return parse_postfix(ps);
}

/* parse_cast
 *
 *   static Node *parse_cast(Parser *ps);
 *
 * Parses as, which binds tighter than arithmetic, so a as u16 + b converts only a.
 *
 * Parameters
 *   ps - the parser
 *
 * Return value
 *   The node.
 */
static Node *parse_cast(Parser *ps)
{
    Node *e = parse_unary(ps);
    while (at(ps, T_AS)) {
        Node *n = node(ps, N_CAST);
        ps->t = ps->t + 1;
        n->a = e;
        n->b = parse_type(ps, 0, 0);
        e = n;
    }
    return e;
}

/* parse_binary_level
 *
 *   static Node *parse_binary_level(Parser *ps, int level);
 *
 * Parses left-associative binary operators, by precedence. Level 0 binds loosest.
 *
 *   0  + -
 *   1  * / %
 *
 * Parameters
 *   ps    - the parser
 *   level - the level to parse, 0 or 1
 *
 * Return value
 *   The node.
 *
 * Errors
 *   A compile error for ^, << or >>. MicroFahr has no bitwise operators, as & and | are its and and or.
 */
static Node *parse_binary_level(Parser *ps, int level)
{
    Node *e;
    if (level == 2) {
        return parse_cast(ps);
    }
    e = parse_binary_level(ps, level + 1);
    for (;;) {
        TokenKind k = ps->t->kind;
        int here = (level == 0 && (k == T_PLUS || k == T_MINUS))
                || (level == 1 && (k == T_STAR || k == T_SLASH || k == T_PERCENT));
        Node *n;
        if (k == T_CARET || k == T_SHL || k == T_SHR) {
            fail(ps, "MicroFahr has no bitwise operators:");
        }
        if (!here) {
            return e;
        }
        n = node(ps, N_BINARY);
        n->text = ps->t->text;
        ps->t = ps->t + 1;
        n->a = e;
        n->b = parse_binary_level(ps, level + 1);
        e = n;
    }
}

/* parse_comparison
 *
 *   static Node *parse_comparison(Parser *ps);
 *
 * Parses a comparison, x is Undefined, or x in a..b. These do not chain: a < b < c does not mean what
 * it reads as in mathematics, so it is refused.
 *
 * Parameters
 *   ps - the parser
 *
 * Return value
 *   The node.
 *
 * Errors
 *   A compile error for a chained comparison, or if is is not followed by Undefined.
 */
static Node *parse_comparison(Parser *ps)
{
    Node *e = parse_binary_level(ps, 0);
    TokenKind k = ps->t->kind;
    Node *n;
    if (k == T_EQ || k == T_NE || k == T_LT || k == T_LE || k == T_GT || k == T_GE) {
        n = node(ps, N_BINARY);
        n->text = ps->t->text;
        ps->t = ps->t + 1;
        n->a = e;
        n->b = parse_binary_level(ps, 0);
        e = n;
    } else if (k == T_IS) {
        n = node(ps, N_IS_UNDEFINED);
        ps->t = ps->t + 1;
        expect(ps, T_UNDEFINED);
        n->a = e;
        e = n;
    } else if (k == T_IN) {
        n = node(ps, N_IN);
        ps->t = ps->t + 1;
        n->a = e;
        n->b = parse_binary_level(ps, 0);
        expect(ps, T_DOTDOT);
        n->c = parse_binary_level(ps, 0);
        e = n;
    } else {
        return e;
    }
    k = ps->t->kind;
    if (k == T_EQ || k == T_NE || k == T_LT || k == T_LE || k == T_GT || k == T_GE || k == T_IS || k == T_IN) {
        fail(ps, "comparisons do not chain, at|split it with and, like a < b and b < c");
    }
    return e;
}

/* parse_not
 *
 *   static Node *parse_not(Parser *ps);
 *
 * Parses not, or its other spelling !. Both bind looser than comparison, so !a == b is !(a == b).
 *
 * Parameters
 *   ps - the parser
 *
 * Return value
 *   The node.
 */
static Node *parse_not(Parser *ps)
{
    if (at(ps, T_NOT) || at(ps, T_BANG)) {
        Node *n = node(ps, N_UNARY);
        n->text = "not";
        ps->t = ps->t + 1;
        n->a = parse_not(ps);
        return n;
    }
    return parse_comparison(ps);
}

/* parse_and
 *
 *   static Node *parse_and(Parser *ps);
 *
 * Parses a chain of and, or its other spelling &.
 *
 * Parameters
 *   ps - the parser
 *
 * Return value
 *   The node.
 */
static Node *parse_and(Parser *ps)
{
    Node *e = parse_not(ps);
    while (at(ps, T_AND) || at(ps, T_AMP)) {
        Node *n = node(ps, N_BINARY);
        n->text = "and";
        ps->t = ps->t + 1;
        n->a = e;
        n->b = parse_not(ps);
        e = n;
    }
    return e;
}

/* parse_expr
 *
 *   static Node *parse_expr(Parser *ps);
 *
 * Parses a whole expression. or, or its other spelling |, binds loosest.
 *
 * Parameters
 *   ps - the parser
 *
 * Return value
 *   The node.
 *
 * Example
 *   a + b * c as u8 == d or e parses as ((a + (b * (c as u8))) == d) or e.
 */
static Node *parse_expr(Parser *ps)
{
    Node *e = parse_and(ps);
    while (at(ps, T_OR) || at(ps, T_PIPE)) {
        Node *n = node(ps, N_BINARY);
        n->text = "or";
        ps->t = ps->t + 1;
        n->a = e;
        n->b = parse_and(ps);
        e = n;
    }
    return e;
}

/* parse_bound
 *
 *   static Node *parse_bound(Parser *ps);
 *
 * Parses one end of a range type: a number, a negative number, or an expression in parentheses. Nothing wider, so that i8 in 0..100[64] is a
 * range and then an array's length, not an index.
 *
 * Parameters
 *   ps - the parser
 *
 * Return value
 *   The node.
 *
 * Errors
 *   A compile error for anything else.
 */
static Node *parse_bound(Parser *ps)
{
    Node *n;
    if (at(ps, T_MINUS)) {
        n = node(ps, N_UNARY);
        n->text = "-";
        ps->t = ps->t + 1;
        n->a = parse_bound(ps);
        return n;
    }
    if (accept(ps, T_LPAREN)) {
        n = parse_expr(ps);
        expect(ps, T_RPAREN);
        return n;
    }
    if (!at(ps, T_INT) && !at(ps, T_CHAR)) {
        fail(ps, "a range type's ends are numbers, or an expression in parentheses, so not");
    }
    n = node(ps, at(ps, T_INT) ? N_INT : N_CHAR);
    n->value = ps->t->value;
    ps->t = ps->t + 1;
    return n;
}

/* parse_type
 *
 *   static Node *parse_type(Parser *ps, int allow_unsized, int allow_pointer);
 *
 * Parses a type: modulo if its arithmetic wraps, a base type, then in from..to for a range type, then any number of array dimensions, then any
 * number of * or ptr, which mean the same.
 *
 * Parameters
 *   ps            - the parser
 *   allow_unsized - 1 if [] is allowed with no pointer after it, which only a borrow's parameter type may have
 *   allow_pointer - 0 after as and in a cast, where a * is a multiplication, and there is no converting to a pointer
 *
 * Return value
 *   The N_TYPE node. A pointer's node has the text ptr, and what it points to in b.
 *
 * Errors
 *   A compile error if no type starts here, or for [] where it is not allowed.
 *
 * Example
 *   u8[H][W], read u8[] text, u8[] *buffer, Point ptr p, modulo u64 seed, i64 in 0..100 score, i8 in -100..101[64] samples.
 */
static Node *parse_type(Parser *ps, int allow_unsized, int allow_pointer)
{
    Node *n = node(ps, N_TYPE);
    Node **tail = &n->a;
    int unsized = 0;
    if (at(ps, T_PTR)) {
        fail(ps, "a pointer's type is written after what it points to, as i64 ptr p or i64 *p, so not");
    }
    if (accept(ps, T_MODULO)) {
        n->flag = 1;
    }
    if (!at_type(ps) || at(ps, T_MODULO)) {
        fail(ps, "expected a type here, not");
    }
    n->text = ps->t->text;
    ps->t = ps->t + 1;
    if (at(ps, T_QUESTION)) {
        fail(ps, "there is no ? here, so not|handle Undefined with is Undefined, else or skip");
    }
    /* A range type. Not after as or in a cast, where in is the test. */
    if (allow_pointer && accept(ps, T_IN)) {
        n->c = parse_bound(ps);
        expect(ps, T_DOTDOT);
        n->d = parse_bound(ps);
    }
    while (at(ps, T_LBRACKET)) {
        Node *d;
        ps->t = ps->t + 1;
        if (at(ps, T_RBRACKET)) {
            unsized = 1;
            d = node(ps, N_UNSIZED);
        } else {
            d = parse_expr(ps);
        }
        expect(ps, T_RBRACKET);
        *tail = d;
        tail = &d->next;
    }
    if (allow_pointer) {
        while (at(ps, T_STAR) || at(ps, T_PTR)) {
            Node *wrap = node(ps, N_TYPE);
            wrap->text = "ptr";
            wrap->b = n;
            ps->t = ps->t + 1;
            n = wrap;
            unsized = 0;
        }
    }
    if (unsized && !allow_unsized) {
        fail(ps, "only a read or edit parameter or a pointer can leave an array's size out, so not before");
    }
    return n;
}

/* parse_after_value
 *
 *   static void parse_after_value(Parser *ps, Node *stmt);
 *
 * Parses what may follow the value of a declaration or an assignment: else with a block, or skip.
 *
 * Parameters
 *   ps   - the parser
 *   stmt - the N_VAR or N_ASSIGN node, whose c and flag are set
 *
 * Return value
 *   None.
 */
static void parse_after_value(Parser *ps, Node *stmt)
{
    if (accept(ps, T_ELSE)) {
        stmt->c = parse_block(ps);
    } else if (accept(ps, T_SKIP)) {
        stmt->flag = 1;
    }
}

/* parse_if
 *
 *   static Node *parse_if(Parser *ps);
 *
 * Parses an if, with any else if and else after it. The condition's parentheses and the block's braces
 * are required, so there is no dangling else.
 *
 * Parameters
 *   ps - the parser, positioned on if
 *
 * Return value
 *   The N_IF node.
 */
static Node *parse_if(Parser *ps)
{
    Node *n = node(ps, N_IF);
    expect(ps, T_IF);
    expect(ps, T_LPAREN);
    n->a = parse_expr(ps);
    expect(ps, T_RPAREN);
    n->b = parse_block(ps);
    if (accept(ps, T_ELSE)) {
        n->c = at(ps, T_IF) ? parse_if(ps) : parse_block(ps);
    }
    return n;
}

/* parse_simple
 *
 *   static Node *parse_simple(Parser *ps);
 *
 * Parses what can stand as a for loop's update, and as most of a statement: ++i, i++, --i, i--, an assignment, or a
 * call. It does not take a semicolon. ++ and -- are statements, not part of expressions, so what a[i++] = i++ means
 * is never a question.
 *
 * Parameters
 *   ps - the parser
 *
 * Return value
 *   The node.
 *
 * Errors
 *   A compile error for an expression whose value is never used, or a declaration of a type that does not exist.
 */
static Node *parse_simple(Parser *ps)
{
    Node *n;
    Node *e;
    if (at(ps, T_INC) || at(ps, T_DEC)) {
        n = node(ps, N_STEP);
        n->text = ps->t->text;
        n->flag = 1;
        ps->t = ps->t + 1;
        n->a = parse_postfix(ps);
        return n;
    }
    e = parse_expr(ps);
    if (at(ps, T_INC) || at(ps, T_DEC)) {
        n = node(ps, N_STEP);
        n->text = ps->t->text;
        ps->t = ps->t + 1;
        n->a = e;
        return n;
    }
    if (at(ps, T_ASSIGN)) {
        n = node(ps, N_ASSIGN);
        ps->t = ps->t + 1;
        n->a = e;
        n->b = parse_expr(ps);
        parse_after_value(ps, n);
        return n;
    }
    if (e->kind == N_NAME && at(ps, T_NAME)) {
        mf_error(e->file, e->line, e->col, "this type does not exist", e->text);
    }
    if (e->kind != N_CALL) {
        fail(ps, "a value is computed here and never used, before");
    }
    n = node(ps, N_EXPR);
    n->a = e;
    return n;
}

/* parse_for
 *
 *   static Node *parse_for(Parser *ps);
 *
 * Parses a C-style for: a first statement, a condition, an update and a body. Any part but the body may be left out.
 *
 * Parameters
 *   ps - the parser, positioned on for
 *
 * Return value
 *   The N_FOR node. A part left out is NULL.
 *
 * Notes
 *   The next pass recognises the common shape, for (i64 i = a; i < b; i++), and knows the range of i from it.
 *
 * Example
 *   for (i64 i = 0; i < 5; i++) { ... }
 */
static Node *parse_for(Parser *ps)
{
    Node *n = node(ps, N_FOR);
    expect(ps, T_FOR);
    expect(ps, T_LPAREN);
    if (!accept(ps, T_SEMI)) {
        n->a = parse_statement(ps);
    }
    if (!at(ps, T_SEMI)) {
        n->b = parse_expr(ps);
    }
    expect(ps, T_SEMI);
    if (!at(ps, T_RPAREN)) {
        n->c = parse_simple(ps);
    }
    expect(ps, T_RPAREN);
    n->d = parse_block(ps);
    return n;
}

/* parse_statement
 *
 *   static Node *parse_statement(Parser *ps);
 *
 * Parses one statement: a block, a control statement, a declaration, an assignment, or a call.
 *
 * Parameters
 *   ps - the parser
 *
 * Return value
 *   The node.
 *
 * Errors
 *   A compile error for a declaration with no name, or an expression that is left unused. See parse_simple.
 */
static Node *parse_statement(Parser *ps)
{
    Node *n;
    switch (ps->t->kind) {
    case T_LBRACE:
        return parse_block(ps);
    case T_IF:
        return parse_if(ps);
    case T_FOR:
        return parse_for(ps);
    case T_WHILE:
        n = node(ps, N_WHILE);
        ps->t = ps->t + 1;
        expect(ps, T_LPAREN);
        n->a = parse_expr(ps);
        expect(ps, T_RPAREN);
        n->b = parse_block(ps);
        return n;
    case T_RETURN:
        n = node(ps, N_RETURN);
        ps->t = ps->t + 1;
        if (!at(ps, T_SEMI)) {
            n->a = parse_expr(ps);
        }
        expect(ps, T_SEMI);
        return n;
    case T_BREAK:
    case T_CONTINUE:
        n = node(ps, ps->t->kind == T_BREAK ? N_BREAK : N_CONTINUE);
        ps->t = ps->t + 1;
        expect(ps, T_SEMI);
        return n;
    default:
        break;
    }
    if (at_type(ps)) {
        n = node(ps, N_VAR);
        n->a = parse_type(ps, 0, 1);
        n->text = expect(ps, T_NAME)->text;
        if (accept(ps, T_ASSIGN)) {
            n->b = parse_expr(ps);
            parse_after_value(ps, n);
        }
        expect(ps, T_SEMI);
        return n;
    }
    n = parse_simple(ps);
    expect(ps, T_SEMI);
    return n;
}

/* parse_block
 *
 *   static Node *parse_block(Parser *ps);
 *
 * Parses statements between braces.
 *
 * Parameters
 *   ps - the parser, positioned on {
 *
 * Return value
 *   The N_BLOCK node.
 */
static Node *parse_block(Parser *ps)
{
    Node *n = node(ps, N_BLOCK);
    Node **tail = &n->a;
    expect(ps, T_LBRACE);
    while (!at(ps, T_RBRACE)) {
        Node *s;
        if (at(ps, T_EOF)) {
            fail(ps, "this block does not end");
        }
        s = parse_statement(ps);
        *tail = s;
        tail = &s->next;
    }
    ps->t = ps->t + 1;
    return n;
}

/* parse_params
 *
 *   static Node *parse_params(Parser *ps);
 *
 * Parses a parameter list, after its opening parenthesis, up to and including the closing one. A
 * parameter is passed by value unless marked read or edit.
 *
 * Parameters
 *   ps - the parser
 *
 * Return value
 *   The first N_PARAM, linked through next, or NULL if there are none.
 *
 * Errors
 *   A compile error for an unsized array that is not a borrow.
 */
static Node *parse_params(Parser *ps)
{
    Node *first = NULL;
    Node **tail = &first;
    if (accept(ps, T_RPAREN)) {
        return NULL;
    }
    do {
        Node *p = node(ps, N_PARAM);
        if (accept(ps, T_READ)) {
            p->flag = PASS_READ;
        } else if (accept(ps, T_EDIT)) {
            p->flag = PASS_EDIT;
        }
        p->a = parse_type(ps, p->flag != PASS_VALUE, 1);
        p->text = expect(ps, T_NAME)->text;
        *tail = p;
        tail = &p->next;
    } while (accept(ps, T_COMMA));
    expect(ps, T_RPAREN);
    return first;
}

/* refuse_marker
 *
 *   static void refuse_marker(const Parser *ps);
 *
 * Refuses gc and ngc. Both words are reserved for Fahr, so MicroFahr code stays clear of them, but memory
 * here is only ever managed by hand, so there is nothing to choose between.
 *
 * Parameters
 *   ps - the parser
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error if the current token is gc or ngc.
 */
static void refuse_marker(const Parser *ps)
{
    if (at(ps, T_GC) || at(ps, T_NGC)) {
        fail(ps, "MicroFahr only has manual allocation, so leave this out:");
    }
}

/* parse_global
 *
 *   static Node *parse_global(Parser *ps);
 *
 * Parses the global block. A project has one, which is what removes any question of order between files.
 *
 * Parameters
 *   ps - the parser, positioned on global
 *
 * Return value
 *   The first N_GVAR, linked through next, or NULL if the block is empty.
 *
 * Errors
 *   A compile error for a second block.
 */
static Node *parse_global(Parser *ps)
{
    Node *first = NULL;
    Node **tail = &first;
    if (ps->seen_global) {
        fail(ps, "a project has one global block, and this is the second");
    }
    ps->seen_global = 1;
    expect(ps, T_GLOBAL);
    expect(ps, T_LBRACE);
    while (!accept(ps, T_RBRACE)) {
        Node *g = node(ps, N_GVAR);
        refuse_marker(ps);
        g->a = parse_type(ps, 0, 1);
        g->text = expect(ps, T_NAME)->text;
        if (accept(ps, T_ASSIGN)) {
            g->b = parse_expr(ps);
        }
        expect(ps, T_SEMI);
        *tail = g;
        tail = &g->next;
    }
    return first;
}

/* parse_struct
 *
 *   static Node *parse_struct(Parser *ps);
 *
 * Parses a struct, and records its name so later statements can recognise it as a type.
 *
 * Parameters
 *   ps - the parser, positioned on struct
 *
 * Return value
 *   The N_STRUCT node.
 *
 * Errors
 *   A compile error if there are more than MAX_STRUCTS structs.
 */
static Node *parse_struct(Parser *ps)
{
    Node *n = node(ps, N_STRUCT);
    Node **tail = &n->a;
    expect(ps, T_STRUCT);
    n->text = expect(ps, T_NAME)->text;
    if (ps->struct_count == MAX_STRUCTS) {
        fail(ps, "too many structs at");
    }
    ps->structs[ps->struct_count] = n->text;
    ps->struct_count = ps->struct_count + 1;
    expect(ps, T_LBRACE);
    while (!accept(ps, T_RBRACE)) {
        Node *f = node(ps, N_FIELD);
        f->a = parse_type(ps, 0, 1);
        f->text = expect(ps, T_NAME)->text;
        expect(ps, T_SEMI);
        *tail = f;
        tail = &f->next;
    }
    return n;
}

/* parse_item
 *
 *   static Node *parse_item(Parser *ps);
 *
 * Parses one top-level item, other than the global block: a host call, a struct or a function.
 *
 * Parameters
 *   ps - the parser
 *
 * Return value
 *   The node.
 *
 * Errors
 *   A compile error if no item starts here, or for const, which waits for Fahr.
 */
static Node *parse_item(Parser *ps)
{
    Node *n;
    if (at(ps, T_CONST)) {
        fail(ps, "MicroFahr has labels for this, like @WIDTH (320), and no");
    }
    if (at(ps, T_HOST)) {
        n = node(ps, N_HOST);
        ps->t = ps->t + 1;
        n->a = parse_type(ps, 0, 1);
        n->text = expect(ps, T_NAME)->text;
        expect(ps, T_LPAREN);
        n->b = parse_params(ps);
        expect(ps, T_ASSIGN);
        n->value = expect(ps, T_INT)->value;
        expect(ps, T_SEMI);
        return n;
    }
    if (at(ps, T_STRUCT)) {
        return parse_struct(ps);
    }
    n = node(ps, N_FUNC);
    refuse_marker(ps);
    n->a = parse_type(ps, 0, 1);
    n->text = expect(ps, T_NAME)->text;
    expect(ps, T_LPAREN);
    n->b = parse_params(ps);
    n->c = parse_block(ps);
    return n;
}

/* parse_program
 *
 *   Node *parse_program(const TokenList *tokens);
 *
 * Parses every file's tokens into one syntax tree.
 *
 * Parameters
 *   tokens - the tokens from lex_source, with T_EOF ending each file
 *
 * Return value
 *   The N_PROGRAM node, whose a is the first item, linked through next. Globals appear as N_GVAR items
 *   where the block was written.
 *
 * Errors
 *   A compile error for anything that is not valid MicroFahr syntax. The first error stops the compiler.
 *
 * Example
 *   lex_source("life.mfahr", text, &tokens); Node *tree = parse_program(&tokens);
 */
Node *parse_program(const TokenList *tokens)
{
    Parser ps;
    Node *program;
    Node **tail;
    ps.t = tokens->items;
    ps.struct_count = 0;
    ps.seen_global = 0;
    program = node(&ps, N_PROGRAM);
    tail = &program->a;
    for (;;) {
        /* A file's end is only allowed here, between items, so nothing can start in one file and finish in the next. */
        if (at(&ps, T_EOF)) {
            if (ps.t == tokens->items + tokens->count - 1) {
                break;
            }
            ps.t = ps.t + 1;
        } else if (at(&ps, T_GLOBAL)) {
            Node *g = parse_global(&ps);
            *tail = g;
            while (*tail != NULL) {
                tail = &(*tail)->next;
            }
        } else {
            Node *n = parse_item(&ps);
            *tail = n;
            tail = &n->next;
        }
    }
    return program;
}

/* dump_list
 *
 *   static void dump_list(const Node *n);
 *
 * Prints every node in a list, each with a space before it.
 *
 * Parameters
 *   n - the first node, or NULL
 *
 * Return value
 *   None.
 */
static void dump_list(const Node *n)
{
    while (n != NULL) {
        printf(" ");
        dump_node(n);
        n = n->next;
    }
}

/* dump_node
 *
 *   void dump_node(const Node *n);
 *
 * Prints a tree as nested parentheses. The tests compare against this, so changing the format means
 * changing them.
 *
 * Parameters
 *   n - the node, or NULL, which prints as _
 *
 * Return value
 *   None. Prints to standard output.
 *
 * Example
 *   a + b * c prints as (+ a (* b c)).
 */
void dump_node(const Node *n)
{
    if (n == NULL) {
        printf("_");
        return;
    }
    switch (n->kind) {
    case N_PROGRAM: printf("(program"); dump_list(n->a); printf(")"); break;
    case N_HOST: printf("(host "); dump_node(n->a); printf(" %s (", n->text); dump_list(n->b); printf(") %llu)", (unsigned long long)n->value); break;
    case N_GVAR: printf("(global "); dump_node(n->a); printf(" %s ", n->text); dump_node(n->b); printf(")"); break;
    case N_STRUCT: printf("(struct %s", n->text); dump_list(n->a); printf(")"); break;
    case N_FIELD: printf("(field "); dump_node(n->a); printf(" %s)", n->text); break;
    case N_FUNC: printf("(func "); dump_node(n->a); printf(" %s (", n->text); dump_list(n->b); printf(") "); dump_node(n->c); printf(")"); break;
    case N_PARAM: printf("(%s ", n->flag == PASS_READ ? "read" : n->flag == PASS_EDIT ? "edit" : "value"); dump_node(n->a); printf(" %s)", n->text); break;
    case N_TYPE: printf("(type %s%s", n->flag ? "modulo " : "", n->text); if (n->c != NULL) { printf(" in "); dump_node(n->c); printf(".."); dump_node(n->d); } if (n->b != NULL) { printf(" "); dump_node(n->b); } dump_list(n->a); printf(")"); break;
    case N_UNSIZED: printf("[]"); break;
    case N_BLOCK: printf("(block"); dump_list(n->a); printf(")"); break;
    case N_IF: printf("(if "); dump_node(n->a); printf(" "); dump_node(n->b); printf(" "); dump_node(n->c); printf(")"); break;
    case N_WHILE: printf("(while "); dump_node(n->a); printf(" "); dump_node(n->b); printf(")"); break;
    case N_FOR: printf("(for "); dump_node(n->a); printf(" "); dump_node(n->b); printf(" "); dump_node(n->c); printf(" "); dump_node(n->d); printf(")"); break;
    case N_STEP: printf("(%s%s ", n->flag ? "prefix" : "postfix", n->text); dump_node(n->a); printf(")"); break;
    case N_RETURN: printf("(return "); dump_node(n->a); printf(")"); break;
    case N_BREAK: printf("(break)"); break;
    case N_CONTINUE: printf("(continue)"); break;
    case N_VAR: printf("(var "); dump_node(n->a); printf(" %s ", n->text); dump_node(n->b); printf(" "); dump_node(n->c); printf("%s)", n->flag ? " skip" : ""); break;
    case N_ASSIGN: printf("(= "); dump_node(n->a); printf(" "); dump_node(n->b); printf(" "); dump_node(n->c); printf("%s)", n->flag ? " skip" : ""); break;
    case N_EXPR: dump_node(n->a); break;
    case N_INT: case N_CHAR: printf("%llu", (unsigned long long)n->value); break;
    case N_FLOAT: printf("%s", n->text); break;
    case N_STRING: printf("(string %llu)", (unsigned long long)n->value); break;
    case N_BOOL: printf("%s", n->value ? "true" : "false"); break;
    case N_UNDEFINED: printf("Undefined"); break;
    case N_NAME: printf("%s", n->text); break;
    case N_UNARY: printf("(%s ", n->text); dump_node(n->a); printf(")"); break;
    case N_BINARY: printf("(%s ", n->text); dump_node(n->a); printf(" "); dump_node(n->b); printf(")"); break;
    case N_INDEX: printf("(index "); dump_node(n->a); printf(" "); dump_node(n->b); printf(")"); break;
    case N_MEMBER: printf("(member "); dump_node(n->a); printf(" %s)", n->text); break;
    case N_CALL: printf("(call %s", n->text); dump_list(n->a); printf(")"); break;
    case N_CAST: printf("(as "); dump_node(n->a); printf(" "); dump_node(n->b); printf(")"); break;
    case N_DEREF: printf("(deref "); dump_node(n->a); printf(")"); break;
    case N_ADDR: printf("(addr "); dump_node(n->a); printf(")"); break;
    case N_ALLOC: printf("(alloc "); dump_node(n->a); printf(" "); dump_node(n->b); printf(")"); break;
    case N_IS_UNDEFINED: printf("(is-undefined "); dump_node(n->a); printf(")"); break;
    case N_IN: printf("(in "); dump_node(n->a); printf(" "); dump_node(n->b); printf(" "); dump_node(n->c); printf(")"); break;
    }
}
