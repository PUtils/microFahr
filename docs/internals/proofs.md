# `src/proofs.c`

Proofs in a program: spec, theorem and example items, taken out before lexing and written, with the program's labels and its functions inside the slice, to a file for nanoFahr's prover. See docs/prover.md.

## `buf_add`

```c
static void buf_add(Buf *b, const char *s);
```

Appends text to a growing buffer, which stays terminated by a zero byte.


**Parameters**

- b - the buffer, zeroed before its first use
- s - the text


**Return value**

- None.


**Errors**

- Exits with status 1 when out of memory.

## `buf_printf`

```c
static void buf_printf(Buf *b, const char *format, ...);
```

Appends formatted text to a growing buffer.


**Parameters**

- b      - the buffer
- format - a printf format, whose result is under 512 bytes


**Return value**

- None.

## `starts_word`

```c
static int starts_word(const char *p, const char *word);
```

Tests whether the text starts with a word, followed by something that cannot continue a name.


**Parameters**

- p    - the text
- word - the word


**Return value**

- 1 if it does, otherwise 0.

## `comment_line`

```c
static int comment_line(const char *p);
```

Tests whether a line holds a // comment and nothing else.


**Parameters**

- p - the line's first character


**Return value**

- 1 if it does, otherwise 0.

## `proofs_take`

```c
char *proofs_take(const char *file, char *src);
```

Takes the proof items out of a source file, before it is lexed. An item starts with spec, theorem or example at the start of a line, outside any
braces, and ends with the first line after it that starts with }. Its text is blanked in src, every character but the line ends becoming a space,
so the program's lines do not move and the program compiles as if the items were not there. The // lines just above an item stay in src, as
comments, and are copied too, as the item's comment.


**Parameters**

- file - the file's name, for errors
- src  - its text, changed in place


**Return value**

- The items' text, with as many lines as src, holding only the items and their comments: line n of it is line n of the file.


**Errors**

- A compile error for an item with no line starting with } to end it.

## `refuse`

```c
static int refuse(Slice *s, const Node *n, const char *why);
```

Records why a function is left out of the slice, the first time only.


**Parameters**

- s   - the translation
- n   - the node that is not in the slice
- why - what about it


**Return value**

- 0, so a translation can return it.

## `plain_i64`

```c
static int plain_i64(const Node *type);
```

Tests whether a type is i64 with nothing more: not an array, not modulo, not a range.


**Parameters**

- type - an N_TYPE


**Return value**

- 1 if it is, otherwise 0.

## `i64_type`

```c
static int i64_type(const Node *type);
```

Tests whether a parameter's or a local's type is i64, with or without a range. A range is proved by the checker wherever it is written, and
changes nothing about what the body does; a parameter's is proved by the caller, so a theorem about the function takes it as a requires.


**Parameters**

- type - an N_TYPE


**Return value**

- 1 if it is, otherwise 0.

## `find_local`

```c
static int find_local(const Slice *s, const char *name);
```

Finds the slot of the innermost local with a name.


**Parameters**

- s    - the translation
- name - the name


**Return value**

- The slot, or -1 if no local has the name.

## `declare`

```c
static int declare(Slice *s, const Node *n, const char *name);
```

Gives a new local the next slot. Every declaration has its own, so a local that goes out of scope never shares one with a later local.


**Parameters**

- s    - the translation
- n    - the declaration, for the reason if there are too many
- name - the local's name


**Return value**

- Its slot, or -1 with the reason recorded.

## `slice_exp`

```c
static int slice_exp(Slice *s, const Node *e, Buf *out);
```

Writes an expression as the slice's exp: a number, a local, or +, - and * of those.


**Parameters**

- s   - the translation
- e   - the expression
- out - receives its text, such as Bin(Plus, Var(2), Const(1))


**Return value**

- 1, or 0 with the reason recorded if it is not in the slice.

## `slice_cond`

```c
static int slice_cond(Slice *s, const Node *e, Buf *out);
```

Writes a condition as the slice's cond: a < b, a > b, which is b < a, or a == b.


**Parameters**

- s   - the translation
- e   - the condition
- out - receives its text


**Return value**

- 1, or 0 with the reason recorded.

## `slice_loop`

```c
static int slice_loop(Slice *s, const Node *cond, const Node *body, const Node *update, Buf *out);
```

Writes a loop as While(f_whileN_test, f_whileN_body), and its test and body as specs of their own, so that a proof can name them.


**Parameters**

- s      - the translation
- cond   - the loop's condition
- body   - its block
- update - a for loop's update, run after the body, or NULL
- out    - receives the While


**Return value**

- 1, or 0 with the reason recorded.

## `slice_stmt`

```c
static int slice_stmt(Slice *s, const Node *n, Buf *out);
```

Writes one statement as the slice's stmt. A declaration with a value and an assignment to a local are Assign, ++ and -- are Assign of + 1 and
- 1, if and while are If and While, a for loop is its first statement then a While, and a block is its statements. A declaration takes the next
local's number.


**Parameters**

- s   - the translation
- n   - the statement
- out - receives its text


**Return value**

- 1, or 0 with the reason recorded.

## `slice_stmts`

```c
static int slice_stmts(Slice *s, const Node *first, const Node *stop, const Node *extra, Buf *out);
```

Writes a list of statements as one stmt: Skip for none, the statement for one, and Seq(a, rest) for more.


**Parameters**

- s     - the translation
- first - the first statement, the rest following by next, or NULL
- stop  - the statement to stop before, or NULL for the end of the list
- extra - a statement to run after them, a for loop's update, or NULL
- out   - receives the text


**Return value**

- 1, or 0 with the reason recorded.

## `fp_name_ok`

```c
static int fp_name_ok(const char *name);
```

Tests whether a name can be a name in the prover too: letters, digits and _, and not one of its keywords.


**Parameters**

- name - the name


**Return value**

- 1 if it can, otherwise 0.

## `slice_func`

```c
static int slice_func(const Node *f, Buf *out, const char **why, const Node **where);
```

Writes a function as data, if it is inside the slice: specs f_body, the function's statements, and f_result, the expression it returns, and a
spec for the test and the body of each loop. Its parameters are locals 0, 1, ... in order, and each declaration takes the next number.


**Parameters**

- f     - the N_FUNC
- out   - receives the specs, on one line
- why   - receives why it is not in the slice
- where - receives the node that is not


**Return value**

- 1 if it is in the slice, otherwise 0.


**Example**

- i64 add(i64 a, i64 b) { i64 c = a + b; ret c; } gives
- spec stmt add_body() { return Assign(2, Bin(Plus, Var(0), Var(1))); } spec exp add_result() { return Var(2); }

## `label_value`

```c
static int label_value(const char *line, char *name, size_t room, unsigned long long *value);
```

Reads a label whose value is a number alone, as in @W (16).


**Parameters**

- line  - a line of the source
- name  - receives the label's name
- room  - the size of name
- value - receives the number


**Return value**

- 1 for such a label, otherwise 0.

## `proofs_write`

```c
void proofs_write(const char *file, const char *items, const char *src, const Node *program, FILE *to);
```

Writes the file for the prover: the items proofs_take found, each on its own lines, and, on the otherwise empty lines of the program, a spec for
each label whose value is a number, spec num W() { return 16; }, and the specs of each function inside the slice. Line 1 starts with
import slice, sliceRules;. So line n of the result is line n of the source, and an error the prover reports there is about that line. Each
function left out is named on stderr, with why.


**Parameters**

- file    - the source file's name; only its functions are written
- items   - what proofs_take returned for it
- src     - its text, after proofs_take
- program - the checked syntax tree
- to      - where to write


**Return value**

- None.
