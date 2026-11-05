/* The syntax tree. */
#ifndef MF_AST_H
#define MF_AST_H

#include <stdint.h>
#include "lex.h"

typedef enum {
    N_PROGRAM,  /* a: first item */
    N_HOST,     /* text: name. a: return type. b: first param. value: capability */
    N_GVAR,     /* text: name. a: type. b: initial value or NULL */
    N_STRUCT,   /* text: name. a: first field */
    N_FIELD,    /* text: name. a: type */
    N_FUNC,     /* text: name. a: return type. b: first param. c: body */
    N_PARAM,    /* text: name. a: type. flag: PASS_ value */
    N_TYPE,     /* text: base type. a: first dimension, an expression or N_UNSIZED.
                   b: for ptr, what it points to */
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
    N_IS_UNDEFINED, /* a: value */
    N_IN        /* a: value. b: from. c: to */
} NodeKind;

enum { PASS_VALUE = 0, PASS_READ = 1, PASS_EDIT = 2 };

typedef struct Node {
    NodeKind kind;
    int line;
    int col;
    const char *text;
    uint64_t value;
    int flag;
    struct Node *a;
    struct Node *b;
    struct Node *c;
    struct Node *d;
    struct Node *next;  /* the next item in a list */
} Node;

Node *parse_program(const char *file, const TokenList *tokens);
void dump_node(const Node *n);

#endif
