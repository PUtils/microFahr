<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>src/parse.c</code></h1>

The parser: tokens in, a syntax tree out. It checks shape only. Whether a program makes sense, such as whether a name exists or an index is proved in range, is for the next pass.

## `fail`

```c
static void fail(const Parser *ps, const char *message);
```

Reports a compile error at the current token.


**Parameters**

- ps      - the parser
- message - what is wrong


**Return value**

- Does not return.

## `node`

```c
static Node *node(const Parser *ps, NodeKind kind);
```

Makes an empty tree node at the current token's position.


**Parameters**

- ps   - the parser
- kind - the kind of node


**Return value**

- The node, with every other field zero. It lasts as long as the compiler runs.


**Errors**

- Exits with status 1 if out of memory.

## `at`

```c
static int at(const Parser *ps, TokenKind kind);
```

Tests the current token's kind, without consuming it.


**Parameters**

- ps   - the parser
- kind - the kind to test for


**Return value**

- 1 if the current token is of that kind, otherwise 0.

## `accept`

```c
static int accept(Parser *ps, TokenKind kind);
```

Consumes the current token if it is of the given kind.


**Parameters**

- ps   - the parser
- kind - the kind to accept


**Return value**

- 1 if a token was consumed, otherwise 0.

## `expect`

```c
static const Token *expect(Parser *ps, TokenKind kind);
```

Consumes a token that has to be of the given kind.


**Parameters**

- ps   - the parser
- kind - the kind required


**Return value**

- The token.


**Errors**

- A compile error if the current token is anything else, saying what was expected. Declaring a name that a
- label has taken ends up here, and the error says that is what happened.

## `is_struct`

```c
static int is_struct(const Parser *ps, const char *name);
```

Tests whether a name is a struct declared earlier in the file. A statement needs this to tell a
declaration, Point[3] p, from an assignment, a[3] = p.


**Parameters**

- ps   - the parser
- name - the name


**Return value**

- 1 if it names a struct, otherwise 0.

## `at_type`

```c
static int at_type(const Parser *ps);
```

Tests whether a type starts at the current token, including one marked modulo.


**Parameters**

- ps - the parser


**Return value**

- 1 for a built-in type or the name of a struct, otherwise 0.

## `parse_arguments`

```c
static Node *parse_arguments(Parser *ps);
```

Parses a call's arguments, after its opening parenthesis, up to and including the closing one.


**Parameters**

- ps - the parser


**Return value**

- The first argument, linked through next, or NULL if there are none.

## `parse_alloc`

```c
static Node *parse_alloc(Parser *ps);
```

Parses alloc<T>(count), which asks for room for count values of T, and gives a T[] *. It may fail, which
gives Undefined, and the program has to deal with that. free(p) is an ordinary call.


**Parameters**

- ps - the parser, positioned on alloc


**Return value**

- The N_ALLOC node.


**Example**

- u8[] * buffer = alloc<u8>(1024) else { ret 1; };

## `parse_primary`

```c
static Node *parse_primary(Parser *ps);
```

Parses a literal, a name, a call, or an expression in parentheses.


**Parameters**

- ps - the parser


**Return value**

- The node.


**Errors**

- A compile error if no expression starts here.

## `parse_postfix`

```c
static Node *parse_postfix(Parser *ps);
```

Parses a primary expression followed by any number of indexes and field accesses.


**Parameters**

- ps - the parser


**Return value**

- The node.

## `parse_unary`

```c
static Node *parse_unary(Parser *ps);
```

Parses negation, a dereference, *p or ptr p, an address, &x or adr x, and a C-style cast, (u8)x, which means the same as x as u8. Both bind tighter than as, so -x as u8 is (-x) as u8. A parenthesis
opens a cast only when a built-in type comes right after it, so (x) is still a grouping.


**Parameters**

- ps - the parser


**Return value**

- The node.

## `parse_cast`

```c
static Node *parse_cast(Parser *ps);
```

Parses as, which binds tighter than arithmetic, so a as u16 + b converts only a.


**Parameters**

- ps - the parser


**Return value**

- The node.

## `parse_binary_level`

```c
static Node *parse_binary_level(Parser *ps, int level);
```

Parses left-associative binary operators, by precedence. Level 0 binds loosest.

- 0  + -
- 1  * / %


**Parameters**

- ps    - the parser
- level - the level to parse, 0 or 1


**Return value**

- The node.


**Errors**

- A compile error for ^, << or >>. MicroFahr has no bitwise operators, as & and | are its and and or.

## `parse_comparison`

```c
static Node *parse_comparison(Parser *ps);
```

Parses a comparison, x is Undefined, or x in a..b. These do not chain: a < b < c does not mean what
it reads as in mathematics, so it is refused.


**Parameters**

- ps - the parser


**Return value**

- The node.


**Errors**

- A compile error for a chained comparison, or if is is not followed by Undefined.

## `parse_not`

```c
static Node *parse_not(Parser *ps);
```

Parses not, or its other spelling !. Both bind looser than comparison, so !a == b is !(a == b).


**Parameters**

- ps - the parser


**Return value**

- The node.

## `parse_and`

```c
static Node *parse_and(Parser *ps);
```

Parses a chain of and, or its other spelling &.


**Parameters**

- ps - the parser


**Return value**

- The node.

## `parse_expr`

```c
static Node *parse_expr(Parser *ps);
```

Parses a whole expression. or, or its other spelling |, binds loosest.


**Parameters**

- ps - the parser


**Return value**

- The node.


**Example**

- a + b * c as u8 == d or e parses as ((a + (b * (c as u8))) == d) or e.

## `parse_bound`

```c
static Node *parse_bound(Parser *ps);
```

Parses one end of a range type: a number, a negative number, or an expression in parentheses. Nothing wider, so that i8 in 0..100[64] is a
range and then an array's length, not an index.


**Parameters**

- ps - the parser


**Return value**

- The node.


**Errors**

- A compile error for anything else.

## `parse_type`

```c
static Node *parse_type(Parser *ps, int allow_unsized, int allow_pointer);
```

Parses a type: modulo if its arithmetic wraps, a base type, then in from..to for a range type, then any number of array dimensions, then any
number of * or ptr, which mean the same.


**Parameters**

- ps            - the parser
- allow_unsized - 1 if [] is allowed with no pointer after it, which only a borrow's parameter type may have
- allow_pointer - 0 after as and in a cast, where a * is a multiplication, and there is no converting to a pointer


**Return value**

- The N_TYPE node. A pointer's node has the text ptr, and what it points to in b.


**Errors**

- A compile error if no type starts here, or for [] where it is not allowed.


**Example**

- u8[H][W], read u8[] text, u8[] *buffer, Point ptr p, modulo u64 seed, i64 in 0..100 score, i8 in -100..101[64] samples.

## `parse_after_value`

```c
static void parse_after_value(Parser *ps, Node *stmt);
```

Parses what may follow the value of a declaration or an assignment: else with a block, or skip.


**Parameters**

- ps   - the parser
- stmt - the N_VAR or N_ASSIGN node, whose c and flag are set


**Return value**

- None.

## `parse_if`

```c
static Node *parse_if(Parser *ps);
```

Parses an if, with any else if and else after it. The condition's parentheses and the block's braces
are required, so there is no dangling else.


**Parameters**

- ps - the parser, positioned on if


**Return value**

- The N_IF node.

## `parse_simple`

```c
static Node *parse_simple(Parser *ps);
```

Parses what can stand as a for loop's update, and as most of a statement: ++i, i++, --i, i--, an assignment, or a
call. It does not take a semicolon. ++ and -- are statements, not part of expressions, so what a[i++] = i++ means
is never a question.


**Parameters**

- ps - the parser


**Return value**

- The node.


**Errors**

- A compile error for an expression whose value is never used, or a declaration of a type that does not exist.

## `parse_for`

```c
static Node *parse_for(Parser *ps);
```

Parses a C-style for: a first statement, a condition, an update and a body. Any part but the body may be left out.


**Parameters**

- ps - the parser, positioned on for


**Return value**

- The N_FOR node. A part left out is NULL.


**Notes**

- The next pass recognises the common shape, for (i64 i = a; i < b; i++), and knows the range of i from it.


**Example**

- for (i64 i = 0; i < 5; i++) { ... }

## `parse_statement`

```c
static Node *parse_statement(Parser *ps);
```

Parses one statement: a block, a control statement, a declaration, an assignment, or a call.


**Parameters**

- ps - the parser


**Return value**

- The node.


**Errors**

- A compile error for a declaration with no name, or an expression that is left unused. See parse_simple.

## `parse_block`

```c
static Node *parse_block(Parser *ps);
```

Parses statements between braces.


**Parameters**

- ps - the parser, positioned on {


**Return value**

- The N_BLOCK node.

## `parse_params`

```c
static Node *parse_params(Parser *ps);
```

Parses a parameter list, after its opening parenthesis, up to and including the closing one. A
parameter is passed by value unless marked read or edit.


**Parameters**

- ps - the parser


**Return value**

- The first N_PARAM, linked through next, or NULL if there are none.


**Errors**

- A compile error for an unsized array that is not a borrow.

## `refuse_marker`

```c
static void refuse_marker(const Parser *ps);
```

Refuses gc and ngc. Both words are reserved for Fahr, so MicroFahr code stays clear of them, but memory
here is only ever managed by hand, so there is nothing to choose between.


**Parameters**

- ps - the parser


**Return value**

- None.


**Errors**

- A compile error if the current token is gc or ngc.

## `parse_global`

```c
static Node *parse_global(Parser *ps);
```

Parses the global block. A project has one, which is what removes any question of order between files.


**Parameters**

- ps - the parser, positioned on global


**Return value**

- The first N_GVAR, linked through next, or NULL if the block is empty.


**Errors**

- A compile error for a second block.

## `parse_struct`

```c
static Node *parse_struct(Parser *ps);
```

Parses a struct, and records its name so later statements can recognise it as a type.


**Parameters**

- ps - the parser, positioned on struct


**Return value**

- The N_STRUCT node.


**Errors**

- A compile error if there are more than MAX_STRUCTS structs.

## `parse_item`

```c
static Node *parse_item(Parser *ps);
```

Parses one top-level item, other than the global block: a host call, a struct or a function.


**Parameters**

- ps - the parser


**Return value**

- The node.


**Errors**

- A compile error if no item starts here, or for const, which waits for Fahr.

## `parse_program`

```c
Node *parse_program(const TokenList *tokens);
```

Parses every file's tokens into one syntax tree.


**Parameters**

- tokens - the tokens from lex_source, with T_EOF ending each file


**Return value**

- The N_PROGRAM node, whose a is the first item, linked through next. Globals appear as N_GVAR items
- where the block was written.


**Errors**

- A compile error for anything that is not valid MicroFahr syntax. The first error stops the compiler.


**Example**

- lex_source("life.mfahr", text, &tokens); Node *tree = parse_program(&tokens);

## `dump_list`

```c
static void dump_list(const Node *n);
```

Prints every node in a list, each with a space before it.


**Parameters**

- n - the first node, or NULL


**Return value**

- None.

## `dump_node`

```c
void dump_node(const Node *n);
```

Prints a tree as nested parentheses. The tests compare against this, so changing the format means
changing them.


**Parameters**

- n - the node, or NULL, which prints as _


**Return value**

- None. Prints to standard output.


**Example**

- a + b * c prints as (+ a (* b c)).
