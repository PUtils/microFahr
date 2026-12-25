<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>src/gen.c</code></h1>

The code generator: a checked syntax tree in, nanoFahr assembly out. It is simple on purpose. Every local lives in memory, every expression is worked out in the temporaries r6 to r11, and nothing is optimised. It never decides whether a program is safe: the machine keeps it in its sandbox whatever this writes, and a bug here makes a wrong program, not an escape. It does have to keep the language's promises about Undefined, which the tests check against a model written separately. Registers: r0 returns, r1 to r5 are arguments, r6 to r11 are temporaries, r12 and r13 are scratch for a single operation, r14 is the stack pointer, r15 the return address. r0 to r5 are free while an expression is being worked out, as arguments are only loaded just before the call, which is why r5 can stand in when the temporaries run out. A value in a register is a whole word: signed types sign-extended, unsigned zero-extended, and Undefined is the word -2^63 whatever the type. In memory each signed type reserves its own lowest value, so a load and a store of a narrow signed value translate between the two. A frame, from the stack pointer upward: outgoing arguments, locals, spill slots, the saved return address. Each function is generated twice, first to measure those and then to write it, so no offset has to be patched afterwards.

## `fail`

```c
static void fail(const Gen *g, const Node *n, const char *message);
```

Reports something the compiler cannot generate yet, or that a host call cannot express.


**Parameters**

- g       - the generator
- n       - where
- message - what is wrong


**Return value**

- Does not return.

## `dbg_file_id`

```c
static int dbg_file_id(Gen *g, const char *path);
```

The small integer naming a source file in the sidecar (-g), adding it to the table the first
time it is seen.


**Parameters**

- g    - the generator
- path - the source file's path, as the lexer interned it


**Return value**

- The file's id, from 0. Paths past DBG_MAX_FILES all share id 0.

## `dbg_at`

```c
static void dbg_at(Gen *g, const Node *n);
```

Remembers the source position that following instructions came from, so out_text can tag them
in the line table (-g).


**Parameters**

- g - the generator
- n - the node being generated, or NULL; one with no file leaves the position unchanged


**Return value**

- None.

## `dbg_is_instr`

```c
static int dbg_is_instr(const char *s);
```

Whether a generated line is a code instruction (as nfas would count it), rather than a label or
a blank line. mfc's assembly holds only labels and code instructions below the header: a label
is an identifier run ended by ':', everything else with content is an instruction. There is no
data section and the header's directives are written straight to the file, not through out_text.


**Parameters**

- s - the generated line


**Return value**

- 1 if it is one 8-byte code instruction, else 0.

## `dbg_count_instr`

```c
static void dbg_count_instr(Gen *g, const char *text);
```

Accounts for one emitted line in the -g line table: records the source span of a code
instruction and advances the instruction counter for the current phase (body or startup).


**Parameters**

- g    - the generator
- text - the line about to be written


**Return value**

- None.

## `out_text`

```c
static void out_text(Gen *g, const char *text);
```

Adds text to the output, unless this is the measuring pass.


**Parameters**

- g    - the generator
- text - the text


**Return value**

- None.


**Errors**

- Exits with status 1 if memory runs out.

## `op3`

```c
static void op3(Gen *g, const char *op, int a, int b, int c);
```

Writes a three-register instruction.


**Parameters**

- g       - the generator
- op      - the instruction
- a, b, c - the registers


**Return value**

- None.


**Example**

- op3(g, "add", 6, 6, 7) writes add r6, r6, r7.

## `op2`

```c
static void op2(Gen *g, const char *op, int a, int b);
```

Writes a two-register instruction.


**Parameters**

- g    - the generator
- op   - the instruction
- a, b - the registers


**Return value**

- None.

## `mem`

```c
static void mem(Gen *g, const char *op, int value, int base, int64_t off);
```

Writes a load or a store.


**Parameters**

- g     - the generator
- op    - the instruction
- value - the register loaded or stored
- base  - the register holding the address
- off   - added to the address


**Return value**

- None.

## `li`

```c
static void li(Gen *g, int reg, int64_t value);
```

Loads a value that fits a signed 32 bits, which is all the instruction can hold.


**Parameters**

- g     - the generator
- reg   - the register
- value - the value


**Return value**

- None.

## `load_const`

```c
static void load_const(Gen *g, int reg, uint64_t value);
```

Loads any 64-bit value, building one too large for li from its two halves.


**Parameters**

- g     - the generator
- reg   - the register. It cannot be r12 or r13
- value - the value


**Return value**

- None. r12 and r13 are clobbered for a large value.

## `new_label`

```c
static int new_label(Gen *g);
```

Takes a new label number. Both passes over a function take the same numbers.


**Parameters**

- g - the generator


**Return value**

- The number.

## `place`

```c
static void place(Gen *g, int label);
```

Puts a label here.


**Parameters**

- g     - the generator
- label - the label


**Return value**

- None.

## `jump`

```c
static void jump(Gen *g, int label);
```

Writes a jump to a label.


**Parameters**

- g     - the generator
- label - the label


**Return value**

- None.

## `branch`

```c
static void branch(Gen *g, int reg, int label);
```

Writes a jump taken if a register is not zero.


**Parameters**

- g     - the generator
- reg   - the register
- label - the label


**Return value**

- None.

## `jal`

```c
static void jal(Gen *g, int label);
```

Writes a call to a label, with the return address in r15.


**Parameters**

- g     - the generator
- label - the label


**Return value**

- None.

## `temp`

```c
static int temp(int d);
```

Gives the register of a depth of expression.


**Parameters**

- d - the depth, from 0 to TEMPS - 1


**Return value**

- The register, r6 to r11.

## `undefined_word`

```c
static void undefined_word(Gen *g, int reg);
```

Loads the word that means Undefined, -2^63, in as few instructions as it can be done.


**Parameters**

- g   - the generator
- reg - the register. It cannot be r12


**Return value**

- None. r12 is clobbered.

## `is_signed_type`

```c
static int is_signed_type(const Type *t);
```

Tests for a signed integer type.


**Parameters**

- t - the type


**Return value**

- 1 for i8 to i64, otherwise 0.

## `is_big`

```c
static int is_big(const Type *t);
```

Tests for a type too large for a register, which is handled by its address.


**Parameters**

- t - the type


**Return value**

- 1 for an array or a struct, otherwise 0.

## `align_of`

```c
static int64_t align_of(Gen *g, const Node *at, const Type *t);
```

Gives the alignment of a type: its size for a scalar, the largest member's for an array or a struct.


**Parameters**

- g  - the generator
- at - where, for an error
- t  - the type


**Return value**

- The alignment in bytes.

## `field_offset`

```c
static int64_t field_offset(Gen *g, const Node *at, const Type *t, const char *name, int64_t *size);
```

Lays out a struct as C would, each field at the next multiple of its alignment. It gives a field's offset, or the size of the whole.


**Parameters**

- g    - the generator
- at   - where, for an error
- t    - the struct
- name - the field, or NULL to measure the whole
- size - receives the size of the whole, if not NULL


**Return value**

- The field's offset, or 0 with no name.

## `size_of`

```c
static int64_t size_of(Gen *g, const Node *at, const Type *t);
```

Gives the size of a type in memory.


**Parameters**

- g  - the generator
- at - where, for an error
- t  - the type


**Return value**

- The size in bytes.


**Errors**

- A compile error for an array with no fixed size, or one too large to address.

## `load_typed`

```c
static void load_typed(Gen *g, int reg, int base, int64_t off, const Type *t, int known);
```

Loads a scalar. A narrow signed type's reserved value becomes the word for Undefined, unless the checker proved it is not there.


**Parameters**

- g    - the generator
- reg  - the register loaded. It cannot be r12 or r13
- base - the register holding the address
- off  - added to the address
- t    - the type
- known - 1 if the checker proved the value is not Undefined, so the translation can be left out


**Return value**

- None. r12 and r13 are clobbered for a narrow signed type.

## `store_typed`

```c
static void store_typed(Gen *g, int reg, int base, int64_t off, const Type *t, int known);
```

Stores a scalar. The word for Undefined becomes a narrow signed type's reserved value, unless the checker proved the value is not Undefined.


**Parameters**

- g    - the generator
- reg  - the register stored, which may be changed. It cannot be r12 or r13
- base - the register holding the address. It cannot be r12 or r13
- off  - added to the address
- t    - the type
- known - 1 if the checker proved the value is not Undefined


**Return value**

- None. r12 and r13 are clobbered for a narrow signed type.

## `fit_signed`

```c
static void fit_signed(Gen *g, int reg, const Type *t);
```

Makes a word Undefined if it is outside a narrow signed type. The word for Undefined is outside every one of them, so it stays.


**Parameters**

- g   - the generator
- reg - the register. It cannot be r12 or r13
- t   - the type. Nothing is done for i64


**Return value**

- None. r12 and r13 are clobbered.

## `wrap_unsigned`

```c
static void wrap_unsigned(Gen *g, int reg, const Type *t);
```

Keeps the low bits of a word that belong to an unsigned type.


**Parameters**

- g   - the generator
- reg - the register
- t   - the type. Nothing is done for u64


**Return value**

- None. r12 is clobbered.

## `take_spill`

```c
static int64_t take_spill(Gen *g);
```

Takes a spill slot, for a word to be kept while something else is worked out. Give it back with spill_top - 1.


**Parameters**

- g - the generator


**Return value**

- The slot's offset from the stack pointer.

## `take_local`

```c
static int64_t take_local(Gen *g, const Node *at, int64_t size);
```

Takes room among the locals, until the end of the block.


**Parameters**

- g    - the generator
- at   - where, for an error
- size - how many bytes


**Return value**

- Its offset from the start of the locals.


**Errors**

- A compile error if a frame would not fit.

## `add_local`

```c
static Local *add_local(Gen *g, const Node *at, const char *name, Type *type, int kind, int64_t size);
```

Declares a local or a parameter.


**Parameters**

- g    - the generator
- at   - where, for an error
- name - its name
- type - its type
- kind - V_VALUE or V_BORROW
- size - how many bytes of the frame it needs


**Return value**

- The local.


**Errors**

- A compile error for too many in scope.

## `find_local`

```c
static const Local *find_local(const Gen *g, const char *name);
```

Looks up a local, the innermost first.


**Parameters**

- g    - the generator
- name - its name


**Return value**

- The local, or NULL if the name is a global.

## `find_item`

```c
static const Node *find_item(const Gen *g, NodeKind kind, const char *name);
```

Finds a top-level item by name.


**Parameters**

- g    - the generator
- kind - the kind of item
- name - its name


**Return value**

- The item, or NULL.

## `frame_off`

```c
static int64_t frame_off(const Gen *g, const Local *l);
```

Gives a local's offset from the stack pointer.


**Parameters**

- g - the generator
- l - the local


**Return value**

- The offset.

## `dbg_type_tag`

```c
static void dbg_type_tag(char *out, size_t n, const Local *l);
```

The rendering tag the sidecar gives a local's type: a width for a scalar, ptr for an address,
and @name for a struct. A borrow's slot holds the address of what it names, so it is a ptr.


**Parameters**

- out - receives the tag
- n   - its room, in bytes
- l   - the local


**Return value**

- None.

## `dbg_flush_vars`

```c
static void dbg_flush_vars(Gen *g, int keep);
```

When a scope ends, records a var line for every local above `keep` that holds a named value:
its slot at r14 + frame_off, live over [lo_instr, now). mfc keeps every local in memory, so the
convention's frame pointer, r14, is the base of each.


**Parameters**

- g    - the generator
- keep - how many locals remain in scope; those at this index and above are leaving


**Return value**

- None.

## `dbg_record_fun`

```c
static void dbg_record_fun(Gen *g, const Node *f);
```

Records a fun line as a function's label is written: its entry is the body-relative index of
the instruction that follows the label. hi is filled in once the next function's entry is known.


**Parameters**

- g - the generator
- f - the N_FUNC whose label was just emitted


**Return value**

- None.

## `is_const`

```c
static int is_const(const Node *n);
```

Tests for an expression of number literals alone, which the checker has already shown to fit.


**Parameters**

- n - the expression


**Return value**

- 1 if it can be worked out now, otherwise 0.

## `const_value`

```c
static int64_t const_value(const Node *n);
```

Works out an expression is_const accepted. The checker refused anything that divides by zero or does not fit.


**Parameters**

- n - the expression


**Return value**

- Its value. A literal above 2^63 - 1 comes back as the same 64 bits.

## `float_bits`

```c
static uint64_t float_bits(double d);
```

Gives the IEEE encoding of a number, which is how a float sits in a register.


**Parameters**

- d - the number


**Return value**

- Its 64 bits.

## `add_string`

```c
static int64_t add_string(Gen *g, const char *text, int64_t len);
```

Puts a string's bytes in the string table, sharing them with an identical one.


**Parameters**

- g    - the generator
- text - the bytes
- len  - how many


**Return value**

- Its offset in the table.

## `second`

```c
static int second(Gen *g, Node *n, int d, Type *want);
```

Works out a second value while temp(d) holds the first. When the temporaries have run out it spills the first, and the second lands in r5.


**Parameters**

- g    - the generator
- n    - the expression
- d    - the first value's depth
- want - the type it should take, for a literal


**Return value**

- The register holding the second value.

## `gen_arith`

```c
static void gen_arith(Gen *g, const Node *n, const Type *t, char op, int a, int b, int fits);
```

Writes arithmetic. Signed gives Undefined when the result does not fit or an input was it, unsigned wraps, and floats follow IEEE.


**Parameters**

- g  - the generator
- n  - where, for an error
- t  - the type
- op - one of + - * / %
- a  - the register of the first value, which receives the result. It cannot be r12 or r13
- b  - the register of the second. It cannot be r12 or r13
- fits - 1 if the checker proved the result fits, so a narrow signed type needs no range test


**Return value**

- None.

## `gen_compare`

```c
static void gen_compare(Gen *g, const char *op, const Type *t, int rd, int a, int b);
```

Writes a comparison, giving 1 or 0. Both sides are proved, so neither is Undefined.


**Parameters**

- g  - the generator
- op - the operator
- t  - the type compared
- rd - the register receiving the answer
- a  - the left register
- b  - the right register


**Return value**

- None. r12 is clobbered.

## `strip_generation`

```c
static void strip_generation(Gen *g, int reg);
```

Turns a pointer into an address, by clearing the generation above it. A pointer used without this is out of bounds, so forgetting it traps.


**Parameters**

- g   - the generator
- reg - the register


**Return value**

- None. r12 is clobbered.

## `gen_len`

```c
static void gen_len(Gen *g, Node *base, int d);
```

Works out an array's length.


**Parameters**

- g    - the generator
- base - the array, or a pointer to it
- d    - the depth to leave it at


**Return value**

- None.


**Errors**

- A compile error if the length cannot be found.

## `gen_addr`

```c
static void gen_addr(Gen *g, Node *n, int d);
```

Works out where something is in memory.


**Parameters**

- g - the generator
- n - a name, an index, a member, a dereference, or a call returning something big
- d - the depth to leave the address at


**Return value**

- None.


**Errors**

- A compile error for anything else.

## `call_copy`

```c
static void call_copy(Gen *g, int dst, int src, int64_t size);
```

Copies a big value with the runtime's byte loop. It uses only r0 to r5 and r15, so temporaries survive it.


**Parameters**

- g    - the generator
- dst  - the register holding where to
- src  - the register holding where from
- size - how many bytes


**Return value**

- None.

## `call_clear`

```c
static void call_clear(Gen *g, int dst, int64_t size);
```

Clears a big value with the runtime's byte loop. It uses only r0 to r5 and r15, so temporaries survive it.


**Parameters**

- g    - the generator
- dst  - the register holding where
- size - how many bytes


**Return value**

- None.

## `gen_host_call`

```c
static void gen_host_call(Gen *g, const Node *n, const Node *def, const int64_t *slots);
```

Loads the registers of a host call from the spill slots its arguments were worked out into, and makes it. With no borrow it is a word call,
with values in r1 and r2. With one it is a byte call: a read borrow in r1 and r2, an edit borrow in r3 and r4, and a value in r5.


**Parameters**

- g     - the generator
- n     - the call
- def   - the host function
- slots - where each word of the arguments is


**Return value**

- None. The answer is in r0.


**Errors**

- A compile error for a host function whose parameters do not fit those registers.

## `note_call`

```c
static void note_call(Gen *g, int from, int to);
```

Records that one function calls another, for working out how deep the stack can go.


**Parameters**

- g    - the generator
- from - the caller's index
- to   - the callee's index


**Return value**

- None.


**Errors**

- Exits with status 1 if memory runs out.

## `gen_call`

```c
static void gen_call(Gen *g, Node *n, int d);
```

Writes a call. Live temporaries are kept in spill slots, as is each argument until they are all known, as working one out can call
something else. The first five words go in r1 to r5 and the rest on the stack. A big value goes by its address, and the callee copies it. A
borrow is an address, followed by the length if the parameter has no fixed one. A returned struct goes through a hidden first word.


**Parameters**

- g - the generator
- n - the N_CALL
- d - the depth to leave the answer at


**Return value**

- None.

## `gen_cast`

```c
static void gen_cast(Gen *g, Node *n, int d);
```

Writes value as type. To an unsigned type it keeps the low bits. To a signed type, what does not fit gives Undefined. An f64 that is a NaN or
out of range is what does not fit it, and going to an unsigned type it first goes through ftoi, which stops at the ends of a signed 64 bits.


**Parameters**

- g - the generator
- n - the N_CAST
- d - the depth to leave the answer at


**Return value**

- None.

## `gen_in`

```c
static void gen_in(Gen *g, Node *n, int d);
```

Writes value in from..to, which holds if value >= from and value < to.


**Parameters**

- g - the generator
- n - the N_IN
- d - the depth to leave the answer at


**Return value**

- None.

## `gen_dead`

```c
static void gen_dead(Gen *g, int reg);
```

Tests a pointer with the runtime's check, which uses only r0 to r5, r12, r13 and r15, so temporaries survive it.


**Parameters**

- g   - the generator
- reg - the register holding the pointer


**Return value**

- None. r0 is 1 if the pointer is Undefined or what it pointed at has been freed, and otherwise 0.

## `gen_binary`

```c
static void gen_binary(Gen *g, Node *n, int d);
```

Writes a binary operator. The right side of and and or runs only if it is needed.


**Parameters**

- g - the generator
- n - the N_BINARY
- d - the depth to leave the answer at


**Return value**

- None.

## `gen_expr`

```c
static void gen_expr(Gen *g, Node *n, int d, Type *want);
```

Works out an expression into temp(d), leaving the temporaries below it alone. A big value is left as its address.


**Parameters**

- g    - the generator
- n    - the expression
- d    - the depth
- want - the type a literal or Undefined should take, as it has none of its own, or NULL


**Return value**

- None.

## `gen_leave`

```c
static void gen_leave(Gen *g);
```

Jumps to the end of the function, with the answer in r0.


**Parameters**

- g - the generator


**Return value**

- None.

## `gen_value_handled`

```c
static void gen_value_handled(Gen *g, Node *stmt, Type *want);
```

Works out the value of a declaration or an assignment into temp(0), then takes its else block, or its skip, if it is Undefined. For a pointer that
includes being dead, as what follows treats it as proved.


**Parameters**

- g    - the generator
- stmt - the N_VAR or N_ASSIGN
- want - the type being given a value


**Return value**

- None.

## `value_known`

```c
static int value_known(const Node *stmt);
```

Tests whether the value a declaration or an assignment stores is known not to be Undefined: proved by the checker, or handled by else or skip,
which leave before an Undefined value is stored.


**Parameters**

- stmt - the N_VAR or N_ASSIGN


**Return value**

- 1 if it is known, otherwise 0.

## `is_clear`

```c
static int is_clear(const Node *stmt, const Type *t);
```

Tests for = 0 given to an array or a struct, which clears all of it.


**Parameters**

- stmt - the N_VAR or N_ASSIGN
- t    - the type being given a value


**Return value**

- 1 if it is, otherwise 0.

## `gen_var`

```c
static void gen_var(Gen *g, Node *n);
```

Writes a local's declaration. The value is worked out first, as it cannot see the new name.


**Parameters**

- g - the generator
- n - the N_VAR


**Return value**

- None.

## `gen_assign`

```c
static void gen_assign(Gen *g, Node *n);
```

Writes an assignment. Where it goes is worked out first, as the checker proved it before seeing the value, and a call in the value could change an index.


**Parameters**

- g - the generator
- n - the N_ASSIGN


**Return value**

- None.

## `gen_step`

```c
static void gen_step(Gen *g, Node *n);
```

Writes ++ or --.


**Parameters**

- g - the generator
- n - the N_STEP


**Return value**

- None.

## `gen_if`

```c
static void gen_if(Gen *g, Node *n);
```

Writes an if.


**Parameters**

- g - the generator
- n - the N_IF


**Return value**

- None.

## `gen_loop`

```c
static void gen_loop(Gen *g, Node *cond, Node *update, const Node *body);
```

Writes the part a while and a for share: test, body, update, again.


**Parameters**

- g      - the generator
- cond   - the condition, or NULL for always
- update - the update, or NULL
- body   - the block


**Return value**

- None.

## `gen_return`

```c
static void gen_return(Gen *g, Node *n);
```

Writes ret. A big value is copied to the caller's hidden address, which is also the answer.


**Parameters**

- g - the generator
- n - the N_RETURN


**Return value**

- None.

## `gen_block`

```c
static void gen_block(Gen *g, const Node *block);
```

Writes a block. Its locals end with it, and their room can be used again.


**Parameters**

- g     - the generator
- block - the N_BLOCK


**Return value**

- None.

## `gen_statement`

```c
static void gen_statement(Gen *g, Node *n);
```

Writes a statement.


**Parameters**

- g - the generator
- n - the statement


**Return value**

- None.

## `gen_params`

```c
static void gen_params(Gen *g, Node *f);
```

Moves a function's arguments from where the call left them into its frame, then copies any big value in, as the caller keeps its own.


**Parameters**

- g - the generator
- f - the N_FUNC


**Return value**

- None.

## `gen_function_pass`

```c
static void gen_function_pass(Gen *g, Node *f, int first_label);
```

Generates one function once. The stack is sized to the deepest the calls can go, so the frame always fits, and needs no check here.


**Parameters**

- g           - the generator
- f           - the N_FUNC
- first_label - where its labels start, the same for both passes


**Return value**

- None.

## `stack_need`

```c
static int64_t stack_need(Gen *g, int fn, int64_t *memo);
```

Works out the most stack a function can use: its own frame, and the most any function it calls can use. The checker refused recursion, so this
ends.


**Parameters**

- g    - the generator
- fn   - the function's index
- memo - per function, what was already worked out, or -1


**Return value**

- The bytes.

## `place_globals`

```c
static int64_t place_globals(Gen *g, int64_t at);
```

Gives every global its address, each aligned, from a starting point.


**Parameters**

- g  - the generator
- at - where the first may go


**Return value**

- Where the globals end.


**Errors**

- A compile error if they do not fit in memory.

## `gen_function`

```c
static void gen_function(Gen *g, Node *f);
```

Generates a function: once silently to measure its frame, then again to write it.


**Parameters**

- g - the generator
- f - the N_FUNC


**Return value**

- None.

## `gen_rt_dead`

```c
static void gen_rt_dead(Gen *g);
```

Writes the test of a pointer, taking it in r1 and answering in r0. A word of zero is what a cleared pointer holds, and counts as Undefined. A generation
of zero is a pointer to a global, which never dies. Otherwise it is dead unless its generation is the one in its block's header, which can always be
read, as a block is never split, merged or given back.


**Parameters**

- g - the generator


**Return value**

- None.

## `gen_rt_class`

```c
static void gen_rt_class(Gen *g, int size, int cls, int block, int scratch, int one, int64_t state);
```

Writes the search for the power of two that holds a size, then leaves the address of that class's free list head. It ends, at most, 58 doublings on.


**Parameters**

- g       - the generator
- size    - the register holding the size wanted, unchanged
- cls     - a register, which receives the address of the head
- block   - a register, which receives the block's size
- scratch - a register to use
- one     - a register to use
- state   - the address of the allocator's state


**Return value**

- None. r12 and r13 are clobbered.

## `gen_rt_alloc`

```c
static void gen_rt_alloc(Gen *g, int64_t state, int64_t heap_size);
```

Writes alloc, taking a count in r1 and an element's size in r2, and answering in r0. Blocks come in powers of two, each with a free list, so it takes the
same few steps every time, and a block keeps its place and its size forever, which is what makes a generation in its header trustworthy. A new block comes
from the top of the heap, which is still zero, and a used one is cleared here.


**Parameters**

- g         - the generator
- state     - the address of the allocator's state
- heap_size - the bytes the heap has


**Return value**

- None.

## `gen_rt_free`

```c
static void gen_rt_free(Gen *g, int64_t state);
```

Writes free, taking a pointer in r1. Raising the generation is what kills every copy of the pointer. A block whose generation has reached the top is never
used again, and its generation becomes 0, which no pointer to a block has, rather than wrapping round to one an old pointer could have. A pointer already
dead cannot arrive here in a checked program, and if one did, using it unstripped traps.


**Parameters**

- g     - the generator
- state - the address of the allocator's state


**Return value**

- None.

## `gen_runtime`

```c
static void gen_runtime(Gen *g, int64_t state, int64_t heap_size);
```

Writes what the generated code calls, if anything does: the two byte loops, and the allocator.


**Parameters**

- g         - the generator
- state     - the address of the allocator's state
- heap_size - the bytes the heap has


**Return value**

- None.

## `gen_startup`

```c
static void gen_startup(Gen *g, FILE *to, int64_t main_index, int64_t stack, int64_t state);
```

Writes the start of the program, which sets up the stack, stores the strings and the globals' initial values, and calls main. The machine's data
section loads at address 0, where the stack is, so these are stored rather than loaded. Strings go four bytes at a time, so a last partial chunk
writes up to three zero bytes past the table, which is why memory has four bytes more than the table needs.


**Parameters**

- g          - the generator
- to         - the output
- main_index - main's number
- stack      - the stack's size
- state      - the address of the allocator's state, whose first word is where the heap continues


**Return value**

- None.

## `write_sidecar`

```c
static int write_sidecar(Gen *g, const char *dbg_path);
```

Writes the .nfdbg debug-info sidecar (nanoFahr debug/nfdbg-format.md) that mfc has collected
while generating: a run-length line table mapping each instruction to its .mfahr source span,
a var record per named local (its slot in the frame), a fun record per function, and a frame
record declaring mfc's own call convention. Body-relative instruction indices are shifted by
the startup block's length, since the startup block is written first in the .nfb.


**Parameters**

- g        - the generator, holding the collected records
- dbg_path - where to write the sidecar


**Return value**

- 0 on success, or 1 after reporting a write failure. The caller cross-checks the declared
- code_len against the assembled file.

## `generate_program`

```c
void generate_program(const char *file, Node *program, FILE *to, int64_t heap, const char *dbg_path);
```

Writes a checked program as nanoFahr assembly.


**Parameters**

- file     - the first source file's name, for a comment in the output
- program  - the N_PROGRAM, which check_program has accepted
- to       - the output
- heap     - the heap's size in bytes, which only a program using alloc takes up
- dbg_path - where to write a .nfdbg debug-info sidecar (-g), or NULL to write none


**Return value**

- None.


**Errors**

- A compile error for what cannot be generated yet, or memory too large to address.
