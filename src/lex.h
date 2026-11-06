/* Tokens, and the lexer that produces them. */
#ifndef MF_LEX_H
#define MF_LEX_H

#include <stdint.h>

typedef enum {
    T_EOF, T_INT, T_FLOAT, T_CHAR, T_STRING, T_NAME,
    /* keywords */
    T_CONST, T_HOST, T_GLOBAL, T_STRUCT, T_NGC, T_GC, T_READ, T_EDIT, T_IF, T_ELSE, T_WHILE, T_FOR,
    T_IN, T_RETURN, T_BREAK, T_CONTINUE, T_SKIP, T_AS, T_IS, T_AND, T_OR, T_NOT, T_TRUE,
    T_FALSE, T_UNDEFINED, T_ALLOC, T_PTR, T_ADR, T_MODULO, T_TYPE,
    /* punctuation */
    T_LPAREN, T_RPAREN, T_LBRACE, T_RBRACE, T_LBRACKET, T_RBRACKET, T_COMMA, T_SEMI, T_DOT,
    T_DOTDOT, T_QUESTION, T_ASSIGN, T_EQ, T_NE, T_LT, T_LE, T_GT, T_GE, T_PLUS, T_MINUS, T_STAR,
    T_SLASH, T_PERCENT, T_AMP, T_PIPE, T_BANG, T_CARET, T_SHL, T_SHR, T_INC, T_DEC
} TokenKind;

typedef struct {
    TokenKind kind;
    int line;
    int col;
    const char *text;   /* the spelling; for T_STRING, the bytes after escapes */
    uint64_t value;     /* T_INT, T_CHAR: the value. T_STRING: the length in bytes */
    const char *label;  /* the label this token came from, or NULL */
    const char *file;   /* the file it was read from */
} Token;

typedef struct {
    Token *items;
    int count;
} TokenList;

void lex_source(const char *file, const char *src, TokenList *out);
const char *token_name(TokenKind kind);
void mf_error(const char *file, int line, int col, const char *message, const char *detail);
void remember_source(const char *file, const char *text);

#endif
