/* The syntax tree. */
#ifndef MF_AST_H
#define MF_AST_H

#include <stdint.h>
#include <stdio.h>
#include "lex.h"

typedef enum {
    N_PROGRAM,  /* a: first item */
    N_HOST,     /* text: name. a: return type. b: first param. value: capability */
    N_GVAR,     /* text: name. a: type. b: initial value or NULL */
    N_STRUCT,   /* text: name. a: first field */
    N_FIELD,    /* text: name. a: type */
    N_FUNC,     /* text: name. a: return type. b: first param. c: body */
    N_PARAM,    /* text: name. a: type. flag: PASS_ value */
    N_TYPE,     /* text: base type, or ptr for a pointer, whose target is b. flag: 1 for modulo.
                   a: first dimension, an expression or N_UNSIZED. c, d: a range type's from and to, or NULL */
    N_UNSIZED,  /* the [] of an array borrow */
    N_BLOCK,    /* a: first statement */
    N_IF,       /* a: condition. b: then. c: else or NULL */
    N_WHILE,    /* a: condition. b: body */
    N_FOR,      /* a: first statement. b: condition. c: update. d: body */
    N_STEP,     /* text: ++ or --. a: target. flag: 1 if it was written first */
    N_RETURN,   /* a: value or NULL */
    N_BREAK,
    N_CONTINUE,
    N_VAR,      /* text: name. a: type. b: value or NULL. c: else block or NULL. flag: 1 for skip */
    N_ASSIGN,   /* a: target. b: value. c: else block or NULL. flag: 1 for skip */
    N_EXPR,     /* a: the expression */
    N_INT,      /* value */
    N_FLOAT,    /* text: spelling */
    N_CHAR,     /* value */
    N_STRING,   /* text: bytes. value: length */
    N_BOOL,     /* value */
    N_UNDEFINED,
    N_NAME,     /* text */
    N_UNARY,    /* text: operator. a */
    N_BINARY,   /* text: operator. a, b */
    N_INDEX,    /* a: array. b: index */
    N_MEMBER,   /* text: field. a: value */
    N_CALL,     /* text: function. a: first argument */
    N_CAST,     /* a: value. b: type */
    N_ALLOC,    /* a: element type. b: count */
    N_DEREF,    /* a: the pointer */
    N_ADDR,     /* a: what it points at */
    N_IS_UNDEFINED, /* a: value */
    N_IN        /* a: value. b: from. c: to */
} NodeKind;

enum { PASS_VALUE = 0, PASS_READ = 1, PASS_EDIT = 2 };

/* What the type checker knows about a type. */
typedef enum {
    TY_I8, TY_I16, TY_I32, TY_I64, TY_U8, TY_U16, TY_U32, TY_U64, TY_F64, TY_BOOL, TY_VOID, TY_STRUCT, TY_ARRAY, TY_PTR,
    TY_LITERAL, TY_FLOAT_LITERAL, TY_UNDEFINED, TY_STRING
} TypeKind;

typedef struct Type {
    TypeKind kind;
    struct Type *elem;      /* TY_ARRAY, TY_PTR: what it holds */
    int64_t len;            /* TY_ARRAY: the length, or -1 for an unsized borrow */
    const struct Node *def; /* TY_STRUCT: the N_STRUCT */
    int modulo;             /* an unsigned type whose arithmetic wraps, instead of having to be proved not to */
    int has_range;          /* a range type: never Undefined, and always from lo to hi */
    int64_t lo;
    int64_t hi;             /* inclusive, so from..to is lo = from, hi = to - 1 */
} Type;

typedef struct Node {
    NodeKind kind;
    int line;
    int col;
    const char *file;
    const char *text;
    uint64_t value;
    int flag;
    int may_free;       /* N_FUNC: it, or something it calls, could call free. Set by the type checker */
    struct Node *a;
    struct Node *b;
    struct Node *c;
    struct Node *d;
    struct Node *next;  /* the next item in a list */
    Type *type;         /* set by the type checker: an expression's type, or a declaration's */
    int proved;         /* set by the type checker: the expression's value was proved, so a signed one is not Undefined and fits */
} Node;

Node *parse_program(const TokenList *tokens);
void dump_node(const Node *n);
void check_program(Node *program);
void generate_program(const char *file, Node *program, FILE *to, int64_t heap, const char *dbg_path);
char *proofs_take(const char *file, char *src);
void proofs_clauses(const Node *program);
void proofs_write(const char *file, const char *items, const char *src, const Node *program, FILE *to);

#endif
