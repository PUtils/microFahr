<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>src/proofs.c</code></h1>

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
- format - a printf format


**Return value**

- None.


**Errors**

- Exits with status 1 when out of memory.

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

## `take_clause`

```c
static size_t take_clause(const char *file, char *src, size_t at, int line, int *next_line);
```

Takes a loop's invariant or decreases clause out of the program text, and keeps it. A clause starts with its word at the start of a line, between
a loop's condition and its body, and runs to the end of its line, or to a { that ends the line, which stays: the loop's body. It goes on over the
next lines that are indented further than its word, unless one starts with {, invariant or decreases. A // comment in it is dropped, and
its spaces and line ends become single spaces. The clause's text becomes spaces.


**Parameters**

- file      - the file's name
- src       - its text, changed in place
- at        - where the clause's word starts
- line      - the line it is on
- next_line - receives the line after the clause


**Return value**

- Where the program text goes on after the clause.


**Errors**

- A compile error past MAX_CLAUSES clauses.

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

## `find_entry`

```c
static const Local *find_entry(const Slice *s, const char *name);
```

Finds the innermost local with a name.


**Parameters**

- s    - the translation
- name - the name


**Return value**

- The local, or NULL if no local has the name.

## `find_local`

```c
static int find_local(const Slice *s, const char *name);
```

Finds the slot of the innermost local with a name, if it is a number, not an array.


**Parameters**

- s    - the translation
- name - the name


**Return value**

- The slot, or -1 if no local that is a number has the name.

## `declare`

```c
static int declare(Slice *s, const Node *n, const char *name, int array);
```

Gives a new local the next slot. Every declaration has its own, so a local that goes out of scope never shares one with a later local.


**Parameters**

- s     - the translation
- n     - the declaration, for the reason if there are too many
- name  - the local's name
- array - 1 for a read-only array, 0 for a number


**Return value**

- Its slot, or -1 with the reason recorded.

## `slice_array`

```c
static int slice_array(Slice *s, const Node *e, Buf *out);
```

Writes an array, or a row of one, as the slice's exp: an array local is Var(slot), and a[i], where a is one, is Index(a, i).


**Parameters**

- s   - the translation
- e   - the array's expression
- out - receives its text


**Return value**

- 1, or 0 with the reason recorded.

## `slice_exp`

```c
static int slice_exp(Slice *s, const Node *e, Buf *out);
```

Writes an expression as the slice's exp: a number, a local, +, - and * of those, and an element of an array, as a u8 or cast to i64,
which changes nothing about its value.


**Parameters**

- s   - the translation
- e   - the expression
- out - receives its text, such as Bin(Plus, Var(2), Const(1))


**Return value**

- 1, or 0 with the reason recorded if it is not in the slice.

## `slice_cond`

```c
static int slice_cond(Slice *s, const Node *e, Buf *out, int *negated);
```

Writes a condition as the slice's cond: a < b, a > b, which is b < a, or a == b. Where negated is not NULL, also a != b, a <= b and
a >= b, as the cond they are the opposite of: a == b, b < a and a < b.


**Parameters**

- s       - the translation
- e       - the condition
- out     - receives its text
- negated - receives 1 if what is written is the opposite of the condition, else 0; or NULL where only <, > and == are allowed


**Return value**

- 1, or 0 with the reason recorded.

## `slice_call`

```c
static int slice_call(Slice *s, const Node *call, int slot, Buf *out);
```

Writes a call whose value goes into a local as the slice's Call(slot, g_body, g_result, [arguments]): the function called is one written
into the slice before this one, and an argument is an expression, an array parameter or a row of one.


**Parameters**

- s    - the translation
- call - the N_CALL
- slot - the local that receives the value
- out  - receives the text


**Return value**

- 1, or 0 with the reason recorded.

## `holds_loop`

```c
static int holds_loop(const Node *n);
```

Tests whether one statement is a loop or holds one.


**Parameters**

- n - the statement, or NULL


**Return value**

- 1 if it does, otherwise 0.

## `has_loop`

```c
static int has_loop(const Node *n);
```

Tests whether a statement, or any after it in its list, holds a loop.


**Parameters**

- n - the first statement, or NULL


**Return value**

- 1 if one does, otherwise 0.

## `assigns`

```c
static int assigns(const Node *n, const char *name);
```

Tests whether a statement, or any after it in its list, assigns to a name, or steps it with ++ or --.


**Parameters**

- n    - the first statement, or NULL
- name - the name


**Return value**

- 1 if one does, otherwise 0.

## `mentions`

```c
static int mentions(const char *text, const char *name);
```

Tests whether a clause's text uses a name, as a whole word.


**Parameters**

- text - the clause
- name - the name


**Return value**

- 1 if it does, otherwise 0.

## `in_scope`

```c
static int in_scope(const Slice *s, int i);
```

Tests whether the i-th local recorded is the innermost one of its name, so the one a name means here.


**Parameters**

- s - the translation
- i - the local's index


**Return value**

- 1 if it is, otherwise 0.

## `bind_locals`

```c
static void bind_locals(const Slice *s, const char *text, Buf *names, Buf *facts);
```

Gives a clause's names their values: for each local in scope that the clause uses, int NAME for an exists, and e(SLOT) == Num(NAME); or,
for an array, value NAME and e(SLOT) == NAME.


**Parameters**

- s     - the translation, at the loop
- text  - the clause's text
- names - receives int a, int b, or nothing
- facts - receives e(0) == Num(a) and e(2) == Num(b), or nothing


**Return value**

- None.

## `end_line`

```c
static int end_line(const Node *block);
```

Finds the line of the } that ends a block, in the source text, past comments, strings and characters.


**Parameters**

- block - an N_BLOCK, at its {


**Return value**

- The line, or the block's own line if the text is not there.

## `counts_step`

```c
static int counts_step(const Slice *s, const char *inv, const char *stmt, const char *count);
```

Tests whether an invariant counts with count, as row_nonzero(board, y, x), up to a local that a statement assigns, so that a proof of the
invariant after it needs the count's next step.


**Parameters**

- s     - the translation, with the locals in scope
- inv   - the invariant
- stmt  - the statement, as the slice's stmt
- count - the count's name


**Return value**

- 1 if it does, otherwise 0.

## `facts_list`

```c
static void facts_list(const Slice *s, Buf *b, const char *body, const char *inv, const char *measure, int what);
```

Appends what a loop's check is proved with. The prover refuses a fact a step closes without, so it is only what the loop needs: the slice's
rule for each kind of statement its body has, update where it assigns, arith with fit and undefined_word where it computes, index_grid
where it reads an array, a count's next step where its invariant counts up to a local it assigns, and the labels its clauses use.


**Parameters**

- s       - the translation
- b       - receives the list, after a ", " if it is not empty
- body    - the loop's body as the slice's stmt
- inv     - its invariants
- measure - its decreases expression, or ""
- what    - FACTS_RULES or FACTS_COND, FACTS_VALUES, FACTS_LABELS and FACTS_TESTED, or'd


**Return value**

- None.

## `loop_clauses`

```c
static const Clause *loop_clauses(const Node *loop, const Node *body, const Clause **measure, Buf *inv);
```

Finds a loop's invariant and decreases clauses: those between its condition and its body.


**Parameters**

- loop    - the N_WHILE or N_FOR
- body    - its block
- measure - receives its decreases clause, or NULL
- inv     - receives its invariants, each in brackets, joined with and; or NULL not to


**Return value**

- Its first clause, or NULL if it has none.


**Errors**

- A compile error for two decreases clauses.

## `nest_start`

```c
static void nest_start(const Slice *s, const Nest *nest, int number, const char *test, const char *inv, Buf *b);
```

Writes the facts that show a loop's inner loop's invariant where it starts: from the outer invariant and test, through the assignments
before it. A count the inner invariant has and the outer one has not starts at its zero, and a label is needed where the outer test
compares with its number.


**Parameters**

- s      - the translation
- nest   - the outer loop's pieces
- number - the outer loop's number
- test   - its test, as the slice's cond
- inv    - its invariants
- b      - receives the facts


**Return value**

- None.

## `nest_end`

```c
static void nest_end(const Slice *s, const Nest *nest, int number, const char *inv, const char *measure, Buf *b);
```

Writes the facts that show a loop's invariant after a turn, from where its inner loop ends, through the assignments after it. Where the
outer invariant counts up to a local those assign, the count takes its next step, and int_le_antisym puts the inner loop's local at its
bound.


**Parameters**

- s       - the translation
- nest    - the outer loop's pieces
- number  - the outer loop's number
- inv     - its invariants
- measure - its decreases expression, for a proof that it goes down, or NULL
- b       - receives the facts


**Return value**

- None.

## `loop_checks`

```c
static void loop_checks(Slice *s, const Node *loop, const Node *body, const Node *update, const char *test_text, const char *body_text,
```

- int number, const Nest *nest);

Writes what a loop's invariant and decreases clauses mean, and their checks, for the line of its first clause. f_whileN_invariant(start, e) is
the invariants, of the locals' values in e, and each local in scope that the loop never assigns still as it was in start, where the loop
started. f_whileN_measure(e) is the decreases expression. Then theorems the prover proves with no proof written: f_whileN_keeps, a turn of the
body keeps the invariant; with a measure, f_whileN_bounded and f_whileN_turn_ends, a turn ends and takes the measure down, and the measure is
not below 0; and from those, by the slice's rules, f_whileN_result, where the loop ends the invariant holds and the test is false, and
f_whileN_terminates, the loop ends. A proof about the function uses the last two.

A loop with a loop inside has its checks on the line of the } that ends its body, after the inner loop's, which they use: a turn runs the
assignments before the inner loop, then the inner loop, whose _result, or _terminates, says where it ends, then the assignments after it.


**Parameters**

- s      - the translation, with the locals in scope at the loop
- loop   - the N_WHILE or N_FOR
- body   - its block
- update    - a for loop's update, or NULL
- test_text - the test as the slice's cond, as f_whileN_test returns it
- body_text - the body as the slice's stmt, as f_whileN_body returns it
- number    - the loop's number in its function
- nest      - the pieces of its body, for a loop with a loop inside, or NULL


**Return value**

- None.


**Errors**

- A compile error for an inner loop with no invariant, or with no decreases inside a loop that has one.

## `plain_assignment`

```c
static int plain_assignment(const Node *n);
```

Tests whether a statement is a declaration with a value, an assignment, ++ or --, with no call.


**Parameters**

- n - the statement


**Return value**

- 1 if it is, otherwise 0.

## `join_seq`

```c
static void join_seq(char **parts, int count, Buf *out);
```

Writes statements' texts as one stmt: Skip for none, the statement for one, and Seq(a, rest) for more. Frees the texts.


**Parameters**

- parts - the texts
- count - how many
- out   - receives the stmt


**Return value**

- None.

## `slice_nest`

```c
static int slice_nest(Slice *s, const Clause *clause, const Node *body, const Node *update, Buf *out, Nest *nest);
```

Writes the body of a loop with an invariant and a loop inside as Seq(pre, Seq(While(f_whileK_test, f_whileK_body), post)): the assignments
before the inner loop, a for loop's first statement among them, the inner loop, and the assignments after it, the outer for loop's update
among them. So the outer loop's checks can use where the inner loop ends.


**Parameters**

- s      - the translation
- clause - the outer loop's first clause, for errors
- body   - the outer loop's block
- update - its update, or NULL
- out    - receives the body
- nest   - receives the pieces, zeroed before


**Return value**

- 1, or 0 with the reason recorded.


**Errors**

- A compile error for a body with other than one loop among its own statements, and only assignments before and after it.

## `slice_loop`

```c
static int slice_loop(Slice *s, const Node *loop, const Node *cond, const Node *body, const Node *update, Buf *out);
```

Writes a loop as While(f_whileN_test, f_whileN_body), and its test and body as specs of their own, so that a proof can name them, and what
its invariant and decreases clauses say, with their checks: see loop_checks. Loops are numbered in the order they start, so an outer loop's
number is below its inner loops'.


**Parameters**

- s      - the translation
- loop   - the N_WHILE or N_FOR
- cond   - the loop's condition
- body   - its block
- update - a for loop's update, run after the body, or NULL
- out    - receives the While


**Return value**

- 1, or 0 with the reason recorded.

## `proofs_clauses`

```c
void proofs_clauses(const Node *program);
```

Checks that every invariant and decreases clause proofs_take found is on a loop: between its condition and its body.


**Parameters**

- program - the syntax tree, or any statement in it


**Return value**

- None.


**Errors**

- A compile error for a clause on no loop.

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
static int slice_func(const Node *f, Buf *out, Buf *lines, int count, const char **why, const Node **where);
```

Writes a function as data, if it is inside the slice: specs f_body, the function's statements, and f_result, the expression it returns, and a
spec for the test and the body of each loop. Its parameters are locals 0, 1, ... in order, and each declaration takes the next number.


**Parameters**

- f     - the N_FUNC
- out   - receives the specs, on one line
- lines - the output's lines, which receive what each loop's clauses say, on the line of its first clause
- count - how many lines there are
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
