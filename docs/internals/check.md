<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>src/check.c</code></h1>

The type checker. It decides whether a program means anything, and enforces the language's two rules about proof: a value used in a condition, an index or a host call has to be proved not to be Undefined, and an array index has to be proved in range and a divisor not zero. Proof is tracked through the code, with no marker in the types. A proof is only ever made more cautious by what the checker cannot see, so a correct program may need a test written out before it compiles. That is the intended trade.

## `err`

```c
static void err(const Checker *c, const Node *n, const char *message, const char *detail);
```

Reports a compile error at a node.


**Parameters**

- c       - the checker
- n       - where
- message - what is wrong
- detail  - the text it is about, or NULL


**Return value**

- Does not return.

## `is_signed`

```c
static int is_signed(const Type *t);
```

Tests for a signed integer type, the ones that can hold Undefined.


**Parameters**

- t - the type


**Return value**

- 1 for i8 to i64, otherwise 0.

## `is_unsigned`

```c
static int is_unsigned(const Type *t);
```

Tests for an unsigned integer type, which wraps and has no Undefined.


**Parameters**

- t - the type


**Return value**

- 1 for u8 to u64, otherwise 0.

## `is_integer`

```c
static int is_integer(const Type *t);
```

Tests for any integer type, not counting a literal that has no type yet.


**Parameters**

- t - the type


**Return value**

- 1 for i8 to i64 and u8 to u64, otherwise 0.

## `can_be_undefined`

```c
static int can_be_undefined(const Type *t);
```

Tests whether a type can hold Undefined.


**Parameters**

- t - the type


**Return value**

- 1 for a signed integer or a pointer, otherwise 0. A range type never holds Undefined.

## `type_limits`

```c
static int type_limits(const Type *t, int64_t *lo, int64_t *hi);
```

Gives the numbers a type holds. For a signed type the lowest pattern is Undefined, so the range is symmetric. A range type holds its range.


**Parameters**

- t  - the type
- lo - receives the lowest
- hi - receives the highest


**Return value**

- 1 if the limits fit in an int64_t, and 0 for u64, whose highest number does not.

## `type_name`

```c
static const char *type_name(const Type *t);
```

Writes a type for an error message.


**Parameters**

- t - the type


**Return value**

- A new string, which lasts as long as the compiler runs.

## `same_type`

```c
static int same_type(const Type *a, const Type *b);
```

Compares two types exactly, ranges included. This is the test for what is inside an array or behind a pointer, since whatever is written
through one has to keep the other's promise.


**Parameters**

- a - one type
- b - the other


**Return value**

- 1 if they are the same, otherwise 0.

## `type_equal`

```c
static int type_equal(const Type *a, const Type *b);
```

Compares two types. There are no implicit conversions, so this is what decides whether a value fits. A number's range is left out at the
top, since a value is a copy, and adopt checks a range type's range itself. Inside an array or behind a pointer it counts.


**Parameters**

- a - one type
- b - the other


**Return value**

- 1 if they are the same, otherwise 0.

## `range_holds`

```c
static int range_holds(const Type *outer, const Type *inner);
```

Tests whether every value of one type is a value of another of the same kind. Only the ranges differ: a type with no range holds any range,
and a range type holds a range inside its own.


**Parameters**

- outer - the type that has to hold the values
- inner - the type they come from


**Return value**

- 1 if it holds them, otherwise 0.

## `borrow_fits`

```c
static int borrow_fits(const Type *param, const Type *arg, int edit);
```

Tests whether a value can be borrowed by a parameter. It is the same type, or param leaves out the length of an array
with the same elements. A range has to match exactly for edit, since the function writes through the borrow and the owner
keeps its promise. A read borrow can be wider than what it borrows, or have no range at all.


**Parameters**

- param - the parameter's type
- arg   - the argument's type
- edit  - 1 for an edit parameter


**Return value**

- 1 if it fits, otherwise 0.

## `new_type`

```c
static Type *new_type(TypeKind kind, Type *elem, int64_t len, const Node *def);
```

Makes a type.


**Parameters**

- kind - its kind
- elem - for an array or pointer, what it holds, otherwise NULL
- len  - for an array, its length, or -1 for an unsized borrow
- def  - for a struct, its declaration, otherwise NULL


**Return value**

- The type, which lasts as long as the compiler runs.

## `find_item`

```c
static Node *find_item(const Checker *c, NodeKind kind, const char *name);
```

Looks up a top-level declaration.


**Parameters**

- c    - the checker
- kind - N_STRUCT, N_FUNC, N_HOST or N_GVAR
- name - its name


**Return value**

- The node, or NULL if there is none.

## `constant_length`

```c
static int64_t constant_length(Checker *c, Node *n);
```

Works out an array's length, which has to be known at compile time. A label gets here already replaced.


**Parameters**

- c - the checker
- n - the expression between the brackets


**Return value**

- The length, above 0.


**Errors**

- A compile error if it is not a constant, or not above 0.

## `constant_bound`

```c
static int64_t constant_bound(Checker *c, Node *n);
```

Works out one end of a range type, which has to be known at compile time.


**Parameters**

- c - the checker
- n - the expression


**Return value**

- The number.


**Errors**

- A compile error if it is not a constant that fits in 64 bits.

## `zero_fits`

```c
static int zero_fits(const Type *t);
```

Tests whether memory that starts at zero holds a valid value of a type. It does unless the type is a range that leaves 0 out, which matters
wherever memory is cleared rather than written: arrays, struct fields, globals with no initial value, and what alloc gives.


**Parameters**

- t - the type


**Return value**

- 1 if zero is a value of it, otherwise 0.

## `plain`

```c
static Type *plain(Type *t);
```

Gives a range type's type without its range, which is the type of arithmetic on it: x + 1 is not promised to stay in x's range.


**Parameters**

- t - the type


**Return value**

- The same type with no range, or t itself if it has none.

## `type_has_range`

```c
static int type_has_range(const Type *t);
```

Tests whether a range type is anywhere in a type: itself, its elements, what it points at, or a struct's fields. A host writes memory
without the checker seeing it, so nothing it touches can carry a promise.


**Parameters**

- t - the type


**Return value**

- 1 if there is one, otherwise 0.

## `type_of`

```c
static Type *type_of(Checker *c, const Node *n);
```

Turns a written type into a Type. u8[H][W] is H arrays of W bytes, and i64 in 0..100 is a range type, from 0 to 99, which is never
Undefined.


**Parameters**

- c - the checker
- n - the N_TYPE node


**Return value**

- The type.


**Errors**

- A compile error for a struct that does not exist, or an array of void. A range has to be of an integer type, not modulo, not empty, inside
- the type, and has to hold 0 for an array's elements, which start cleared.

## `safe_add`

```c
static int safe_add(int64_t a, int64_t b, int64_t *r);
```

Adds, unless that would overflow, which C leaves undefined.


**Parameters**

- a - one number
- b - the other
- r - receives the sum


**Return value**

- 1 on success, 0 if it would overflow.

## `safe_mul`

```c
static int safe_mul(int64_t a, int64_t b, int64_t *r);
```

Multiplies, unless that would overflow, which C leaves undefined.


**Parameters**

- a - one number
- b - the other
- r - receives the product


**Return value**

- 1 on success, 0 if it would overflow.

## `range_op`

```c
static int range_op(char op, const Value *a, const Value *b, int64_t *lo, int64_t *hi);
```

Works out the range of a + b, a - b or a * b from the ranges of a and b.


**Parameters**

- op - '+', '-' or '*'
- a  - the left value, with a range
- b  - the right value, with a range
- lo - receives the lowest result
- hi - receives the highest result


**Return value**

- 1 on success, 0 if the bounds themselves overflow an int64_t.

## `value_of_type`

```c
static void value_of_type(Value *v, Type *t, int proved);
```

Describes a value of a type about which nothing more is known. A proved number of a narrow type has its type's range, and
anything that cannot hold Undefined is always proved, a range type with its range.


**Parameters**

- v      - receives the description
- t      - the type
- proved - whether it is proved not to be Undefined, for a type that could be


**Return value**

- None.

## `adopt`

```c
static void adopt(const Checker *c, const Node *n, Value *v, Type *want);
```

Gives an untyped literal its type from where it is used, and checks everything else is already that type. There are no
implicit conversions, so anything else is an error.


**Parameters**

- c    - the checker
- n    - the expression, for the error message
- v    - the value, updated in place
- want - the type it has to be


**Return value**

- None.


**Errors**

- A compile error for a literal that does not fit the type, Undefined given to a type that cannot hold it, a value not proved inside a
- range type's range, or any other mismatch, which needs an as.

## `find_var`

```c
static Var *find_var(Checker *c, const char *name);
```

Looks up a variable in scope.


**Parameters**

- c    - the checker
- name - its name


**Return value**

- The variable, or NULL if there is none.

## `add_var`

```c
static Var *add_var(Checker *c, const Node *n, const char *name, Type *type);
```

Declares a variable. Shadowing is refused, so one name means one thing at a time.


**Parameters**

- c    - the checker
- n    - where, for an error message
- name - its name
- type - its type


**Return value**

- The variable, with nothing proved, and counted as having a value, which a local declared with none then clears.


**Errors**

- A compile error if the name is taken by a variable, a function or a struct, or if a function has too many variables.

## `forget_var`

```c
static void forget_var(Var *v);
```

Drops everything proved about a variable, apart from what its type guarantees.


**Parameters**

- v - the variable


**Return value**

- None.

## `root_name`

```c
static const char *root_name(const Node *n);
```

Finds the variable an lvalue is part of.


**Parameters**

- n - the expression


**Return value**

- The name, for a name, an index or a field, otherwise NULL.

## `calls_free`

```c
static int calls_free(const Checker *c, const Node *n);
```

Tests whether code calls free, or a function already known to be able to. Every file is compiled together and there are no function pointers, so this sees
every call there is.


**Parameters**

- c - the checker
- n - the code, and everything after it in its list if n is in one


**Return value**

- 1 if it could free something, otherwise 0.

## `expr_may_free`

```c
static int expr_may_free(const Checker *c, const Node *n);
```

Tests whether working out one expression could free something, leaving out whatever follows it in a list.


**Parameters**

- c - the checker
- n - the expression


**Return value**

- 1 if it could, otherwise 0.

## `find_freeing_functions`

```c
static void find_freeing_functions(const Checker *c);
```

Marks every function that could free something, directly or through what it calls, repeating until nothing changes, which is what handles recursion.


**Parameters**

- c - the checker


**Return value**

- None.

## `through_pointer`

```c
static int through_pointer(const Node *n);
```

Tests whether a place in memory is reached by following a pointer, so that freeing could take it away. Its parts have to be checked already.


**Parameters**

- n - the expression


**Return value**

- 1 if it is, otherwise 0.

## `after_call`

```c
static void after_call(Checker *c);
```

Drops what any call could change: a global could be written, and a pointer could be freed. So an index proved below the length of a global's array or
of what a pointer points at no longer is, as it could be a different, shorter one now, even though the index itself did not change.


**Parameters**

- c - the checker


**Return value**

- None.

## `writes_var`

```c
static int writes_var(const Checker *c, const Node *n, const char *name);
```

Tests whether code could change what is proved about a variable: by assigning to the variable itself, or by passing it to an edit parameter or
free. Writing an element or a field does not count, as nothing is proved about those, and a pointer stays the same pointer.


**Parameters**

- c    - the checker
- n    - the code, and everything after it in its list if n is in one
- name - the variable


**Return value**

- 1 if it could, otherwise 0.

## `has_call`

```c
static int has_call(const Node *n);
```

Tests whether code holds a call.


**Parameters**

- n - the code, and everything after it in its list if n is in one


**Return value**

- 1 if it does, otherwise 0.

## `forget_written`

```c
static void forget_written(Checker *c, const Node *code);
```

Drops what is proved about every variable some code could write, and what any call in it could change. A loop's body may
run many times, and either branch of an if may run, so what they write cannot be relied on afterwards.


**Parameters**

- c    - the checker
- code - the code. Only this one node is looked at, not its list.


**Return value**

- None.

## `forget_effects`

```c
static void forget_effects(Checker *c, const Node *code);
```

Forgets what is proved about everything that running some code once could have changed: what it assigns or lends to edit, and, if it calls
anything, the globals and pointers.


**Parameters**

- c    - the checker
- code - an expression, or a block. Its own node counts too


**Return value**

- None.

## `ends_flow`

```c
static int ends_flow(const Node *n);
```

Tests whether control can never reach what comes after a statement.


**Parameters**

- n - the statement, or NULL


**Return value**

- 1 for return, break, continue, a block ending in one, and an if whose branches both do. Otherwise 0.

## `narrow`

```c
static void narrow(Var *v, int64_t lo, int64_t hi);
```

Applies a new range to a variable, keeping whichever bound is tighter.


**Parameters**

- v  - the variable
- lo - the new lowest
- hi - the new highest


**Return value**

- None. For a u64 with no known top, I64_MAX as hi leaves it with no range, as nothing is known.

## `learn_compare`

```c
static void learn_compare(Checker *c, const char *op, const Node *name, Node *other);
```

Learns from name op other being true: from i < 10, that i is at most 9.


**Parameters**

- c     - the checker
- op    - <, <=, >, >= or ==
- name  - the side that may be a variable
- other - the other side


**Return value**

- None. Learns nothing if name is not a variable, or nothing is known about other.

## `learn`

```c
static void learn(Checker *c, Node *cond, int sense);
```

Learns what a condition being true or false says about variables. This is what makes a test written out in a program count as
a proof. A part that calls something teaches nothing, since the call could change what was compared, and it ends what the parts before
it taught about anything it could change: after g < 4 and f(), g may be anything.


**Parameters**

- c     - the checker
- cond  - the condition, already checked
- sense - 1 if it held, 0 if it did not


**Return value**

- None.


**Example**

- After if (i in 0..W), i is in range inside the branch. After if (x is Undefined) { ret 1; }, x is proved from there on.

## `require_proved`

```c
static void require_proved(const Checker *c, const Node *n, const Value *v, const char *use);
```

Refuses a value that might be Undefined, where the language needs a real one.


**Parameters**

- c   - the checker
- n   - the expression
- v   - its value
- use - what it is being used for, for the message


**Return value**

- None.


**Errors**

- A compile error if it is not proved, saying how to prove it.

## `check_call`

```c
static void check_call(Checker *c, Node *n, Value *out);
```

Checks a call to a function, a host function, or free: the argument count, each argument's type, and how it is passed.


**Parameters**

- c   - the checker
- n   - the N_CALL
- out - receives the result. A signed result or a pointer is never proved, as a signature does not say


**Return value**

- None.


**Errors**

- A compile error for a function that does not exist, the wrong arguments, an edit of something read-only, a host call given a
- value that could be Undefined, or the same value borrowed twice when one of the borrows can write it.

## `check_index`

```c
static void check_index(Checker *c, Node *n, Value *out);
```

Checks a[i]. The index has to be proved a number and proved in range, and anything else is a compile error, so there is no hidden
check at runtime and no surprise stop.


**Parameters**

- c   - the checker
- n   - the N_INDEX
- out - receives the element's value


**Return value**

- None.


**Errors**

- A compile error if it is not an array, or the index is not an integer or not proved in range. An array behind a pointer also
- needs the pointer proved alive.

## `check_member`

```c
static void check_member(Checker *c, Node *n, Value *out);
```

Checks a.field, through a pointer if a is one, and a.len for an array.


**Parameters**

- c   - the checker
- n   - the N_MEMBER
- out - receives the field's value


**Return value**

- None.


**Errors**

- A compile error if the field does not exist, or a pointer is not proved alive.

## `check_arith`

```c
static void check_arith(Checker *c, Node *n, Value *a, Value *b, Value *out);
```

Checks +, -, *, / or % on two values of the same type. A signed result is proved only when the ranges show it cannot overflow, and an
unsigned one wraps. A divisor has to be proved not zero, and anything else is a compile error.


**Parameters**

- c   - the checker
- n   - the N_BINARY
- a   - the left value
- b   - the right value
- out - receives the result


**Return value**

- None.


**Errors**

- A compile error for a non-number, a divisor not proved non-zero, % on a float, or constant arithmetic that overflows.

## `check_binary`

```c
static void check_binary(Checker *c, Node *n, Value *out);
```

Checks a binary operator: arithmetic, a comparison, and or or. The right side of and is checked knowing the left side held, so i < n
and a[i] == 0 works, and the same for or knowing it did not.


**Parameters**

- c   - the checker
- n   - the N_BINARY
- out - receives the result


**Return value**

- None.


**Errors**

- A compile error for and or or on anything but bool, or a comparison of unproved values or of different types. See check_arith.

## `check_cast`

```c
static void check_cast(Checker *c, Node *n, Value *out);
```

Checks value as type. To an unsigned type it keeps the low bits. To a signed type, a value that does not fit gives Undefined, so the
result is proved only if the range shows it fits.


**Parameters**

- c   - the checker
- n   - the N_CAST
- out - receives the result


**Return value**

- None.


**Errors**

- A compile error for anything but numbers, or a value that could be Undefined going to an unsigned type, which could not hold it.

## `is_arith`

```c
static int is_arith(const Node *n);
```

Tests for + - * / or %.


**Parameters**

- n - the node


**Return value**

- 1 if it is arithmetic, otherwise 0.

## `check_expr`

```c
static void check_expr(Checker *c, Node *n, Value *out);
```

Checks an expression, and records on it whether its value was proved, for the code generator. Wrapping, when the destination is modulo, reaches
through arithmetic only: an index, a call's argument or anything else inside starts again, and has to be proved.


**Parameters**

- c   - the checker
- n   - the expression
- out - receives what is known


**Return value**

- None. n->type and n->proved are set.

## `check_wrapping`

```c
static void check_wrapping(Checker *c, Node *n, Value *out, const Type *dest);
```

Checks a value on its way to a destination. If the destination is modulo, the arithmetic giving the value wraps, as the expression follows its
destination's mode.


**Parameters**

- c    - the checker
- n    - the expression
- out  - receives what is known
- dest - where it goes


**Return value**

- None.

## `check_expr_node`

```c
static void check_expr_node(Checker *c, Node *n, Value *out);
```

Checks an expression, and works out what is known about its value.


**Parameters**

- c   - the checker
- n   - the expression
- out - receives what is known


**Return value**

- None. n->type is set.


**Errors**

- A compile error for an unknown name, a variable read before it has a value, or anything the functions it calls refuse.

## `check_block`

```c
static void check_block(Checker *c, Node *block);
```

Checks statements in their own scope, whose variables end with it.


**Parameters**

- c     - the checker
- block - the N_BLOCK


**Return value**

- None.

## `check_handled_value`

```c
static void check_handled_value(Checker *c, Node *stmt, Value *v, Type *want);
```

Checks the value being given to a declaration or an assignment, with any else or skip after it. Either of those proves it. An array or a struct can
be given 0, which clears all of it.


**Parameters**

- c    - the checker
- stmt - the N_VAR or N_ASSIGN, whose b is the value, c the else block and flag the skip
- v    - receives the value
- want - the type it has to be


**Return value**

- None.


**Errors**

- A compile error if the type cannot hold Undefined, an else block can fall through, or skip is used in a function that cannot
- return Undefined.

## `set_var`

```c
static void set_var(Checker *c, Var *var, const Value *v);
```

Records what a variable now holds, and drops anything that depended on its old value.


**Parameters**

- c   - the checker
- var - the variable
- v   - the value given to it


**Return value**

- None.

## `check_assign`

```c
static void check_assign(Checker *c, Node *n);
```

Checks an assignment.


**Parameters**

- c - the checker
- n - the N_ASSIGN


**Return value**

- None.


**Errors**

- A compile error if the target is not something that can be assigned, or it is read-only. See check_handled_value.

## `check_step`

```c
static void check_step(Checker *c, Node *n);
```

Checks ++ or -- on something, outside the update of a loop the compiler recognises. On a signed number the result may be Undefined, so it
is not proved afterwards unless the range shows it cannot overflow. An unsigned number wraps.


**Parameters**

- c - the checker
- n - the N_STEP


**Return value**

- None.


**Errors**

- A compile error for anything but an integer, something read-only, or a range type that could step outside its range.

## `check_if`

```c
static void check_if(Checker *c, Node *n);
```

Checks an if. What the condition says holds inside each branch. Afterwards only what neither branch changed is kept, and if a branch always
leaves, what must be true to get past it holds from there on, which is how if (x is Undefined) { ret 1; } proves x. A variable has a value afterwards
only if every way past the if gave it one.


**Parameters**

- c - the checker
- n - the N_IF


**Return value**

- None.


**Errors**

- A compile error if the condition is not bool.

## `step_direction`

```c
static int step_direction(const Node *update, const char *name);
```

Recognises a loop's update: i++, ++i, i--, --i, i = i + 1 or i = i - 1.


**Parameters**

- update - the update, or NULL
- name   - the counter's name


**Return value**

- 1 if it counts up by one, -1 if it counts down by one, and 0 for anything else.

## `recognise_loop`

```c
static int recognise_loop(Checker *c, Node *n);
```

Recognises the shape the compiler can prove things about: a counter declared in the for, compared against its limit, stepped by one, and not
changed in the body, whose limit stops it before it steps past the last value of its type. If it is, the counter is given its range for the
whole of the body.


**Parameters**

- c - the checker, with the counter already declared by checking the first statement
- n - the N_FOR


**Return value**

- 1 if it was recognised, otherwise 0.


**Example**

- for (i64 i = 0; i < n; i++) and for (i64 i = n - 1; i >= 0; i--).

## `check_for`

```c
static void check_for(Checker *c, Node *n);
```

Checks a C-style for. A loop of the recognised shape proves its counter throughout. Any other is allowed, and proves nothing about what it writes.


**Parameters**

- c - the checker
- n - the N_FOR


**Return value**

- None.


**Errors**

- A compile error if the condition is not bool.

## `check_statement`

```c
static void check_statement(Checker *c, Node *n);
```

Checks one statement.


**Parameters**

- c - the checker
- n - the statement


**Return value**

- None.


**Errors**

- A compile error for break or continue outside a loop, a return of the wrong type, or anything the functions it calls refuse.

## `check_function`

```c
static void check_function(Checker *c, Node *f);
```

Checks a function's body. Its parameters start with nothing proved, since a signature says nothing about Undefined. An unsigned parameter still
has its type's range.


**Parameters**

- c - the checker
- f - the N_FUNC


**Return value**

- None.


**Errors**

- A compile error if it can reach its end without returning a value it has to return.

## `declare_items`

```c
static void declare_items(Checker *c);
```

Works out the type of every top-level declaration, so that functions can call each other in any order.


**Parameters**

- c - the checker


**Return value**

- None.


**Errors**

- A compile error for two declarations with the same name, a struct holding itself by value, a host capability used twice, or a
- global whose initial value is not a constant.

## `visit_calls`

```c
static void visit_calls(Checker *c, const Node *n, int *state);
```

Follows every call in some code, for find_recursion.


**Parameters**

- c     - the checker
- n     - the code, and everything after it in its list if n is in one
- state - per function, by index: 0 not seen, 1 being followed, 2 done


**Return value**

- None.


**Errors**

- A compile error for a call to a function that is still being followed, as that is a cycle.

## `find_recursion`

```c
static void find_recursion(Checker *c);
```

Refuses any cycle of calls, direct or through other functions. Without recursion, the deepest the calls can go is known, and with it the stack a
program needs, so it can never run out. Every file is compiled together and there are no function pointers, so every call is seen.


**Parameters**

- c - the checker


**Return value**

- None.


**Errors**

- A compile error at a call that closes a cycle.

## `check_program`

```c
void check_program(Node *program);
```

Checks a whole program, and records every expression's type in the tree, for code generation.


**Parameters**

- program - the N_PROGRAM from parse_program


**Return value**

- None. It returns only if the program is valid.


**Errors**

- A compile error for anything invalid, and for a program with no i64 main() taking no arguments.


**Example**

- Node *tree = parse_program(&tokens);
- check_program(tree);
