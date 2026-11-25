<h1><img src="logo/microfahr-mark.svg" alt="" height="32"> Proofs in mfc</h1>

**Status: built, 2026-11-20; arrays, calls and nested loops, 2026-11-21.** `mfc --proofs` and `make proofs` work, loop invariants
and measures written in the code are checked, `examples/sum_to.mfahr` is proved: it ends, and returns what it should, and so is Life's
`count`, in `examples/life.mfahr`, which reads a `u8[H][W]` board in two nested loops. The first form of
the proposal of 2026-11-19, with the choices made then: the slice's semantics as it is, a `.fp` file for nanoFahr's prover, and
labels with a number as specs.

nanoFahr's [prover design](https://github.com/PUtils/nanoFahr/blob/main/docs/design/prover.md) wants proofs about programs to live
in the program: `spec` functions, `theorem` blocks and `example` blocks next to the code, with the language's semantics as
definitions. Its first slice is in nanoFahr's `prover/`: a surface language in Fahr's brace style, elaborated to HOL4 terms and
tactics, so HOL4's kernel checks every theorem. This is how `mfc` uses it.

```
i64 sum_to(i64 in 0..1000000 n) {
    i64 total = 0;
    i64 in 0..1000000 i = 0;
    while (i < n)
        invariant 0 <= i and i <= n and n < 1000000
        invariant 0 <= total and total <= 1000000 * i and 2 * total == i * (i + 1)
        decreases n - i
    {
        i = i + 1;
        total = total + i;
    }
    ret total;
}

example {
    assert call(sum_to_body, sum_to_result, [Num(10)], 100) == Some(Num(55));
}

theorem sum_to_correct(fn(num) -> value env, int n)
    requires env(0) == Num(n)
    requires 0 <= n and n < 1000000
    ensures  exists fn(num) -> value env', int t where
                 runs(env, sum_to_body, env') and eval(env', sum_to_result) == Num(t) and 2 * t == n * (n + 1)
{
    let start = update(2, Num(0), update(1, Num(0), env));
    sum_to_while1_terminates(start) by arith(sum_to_while1_invariant, update);
    ...
}
```

## Decided

**Approved by the user, 2026-11-22:** every design choice below. That covers the items' form, the `.fp` file and labels as specs;
the loop clauses and their checks; and the semantics and translation of arrays, out-of-range reads, calls, `!=`, `<=` and `>=`,
nested loops, and the grid definitions `count` is stated with. An item starting at the start of a line and ending at the next line
starting with `}` is a rule for microFahr only: in Fahr, contracts will be part of the grammar. Anything new in syntax or
semantics is the user's to decide.

## How it works

1. **`mfc` takes the items out before it lexes.** An item starts with `spec`, `theorem` or `example` at the start of a line,
   outside any braces, and ends at the next line that starts with `}`. Its text becomes spaces, so the program's lines do not
   move. A file with items compiles to the same bytes as without them, and `tests/proofs.py` checks that it does.
2. **`mfc --proofs out.fp file.mfahr`** writes the items to `out.fp`, each on its own lines, with the `//` comment just above
   each. Every other line is empty, apart from what the next two points put there. So an error the prover reports at
   `out.fp:42` is about line 42 of the `.mfahr` file, and `make proofs` reports it so. Line 1 starts with
   `import slice, sliceRules;`.
3. **A label whose value is a number** becomes `spec num W() { return 16; }`, on the label's line. A label whose name is not a
   name in the prover, such as `my-label`, is named on stderr instead.
4. **A function inside the slice is written as data,** on the line of its name: `spec stmt f_body()` is its statements as the
   slice's syntax tree, `spec exp f_result()` what it returns, and each loop's test and body are specs of their own,
   `f_while1_test` and `f_while1_body`, so a proof can name them. The parameters are locals 0, 1, ... in order, and each
   declaration takes the next number. A function is in the slice if it returns `i64`, takes `i64` by value or `read` arrays of
   `u8`, ends with one `ret` of a value, and uses only declarations of `i64` with a value, assignments to locals, `++`, `--`,
   `if`, `while`, `for` and blocks, with `+ - *` of numbers, locals and array elements, and `<`, `>` and `==`; in an `if`, also
   `!=`, `<=` and `>=`, written as the opposite `==` or `<` with the branches swapped. A range type, as in `i64 in 0..1000000 n`,
   is allowed: the checker proves it wherever it is written, so it changes nothing about what the body does. A parameter's range
   is what a theorem about the function takes as a requires. Each function left out is named on stderr, with why.
   - **An array is a value of its own,** held by its local like a number: `Arr` of its elements, so a `u8[H][W]` is an `Arr` of
     `H` rows, each an `Arr` of `W` numbers. `board[y][x]` is `Index(Index(Var(0), Var(2)), Var(3))`, and `as i64` of an element
     changes nothing. A borrow is read-only, so nothing can change an array, and an array passed to a call is its value: no
     separate argument for memory, and `runs`, `eval` and every theorem about them keep their shape. A read outside an array, or
     of something that is not one, is `Undefined`. The checker proves every index in range, so no program it passes makes one.
   - **A call** is a statement: `i64 v = g(a, b);` or `v = g(a, b);` is `Call(slot, g_body, g_result, [a, b])`, which runs `g`'s
     body on the arguments' values, every other local of `g` `Undefined`, and puts its result in `v`. `g` has to be in the slice
     and come before the caller in the file, so its specs are there to name; an argument is an expression, an array or a row of
     one. A call inside a larger expression, as in `g(a) + 1`, is left out: write it into a local first.
5. **A loop's `invariant` and `decreases` clauses** go between its condition and its body, each starting its own line, and are
   taken out of the program as items are; a clause goes on over lines indented further than its word, and a `{` that ends its
   line is the body's. They are written in the prover's syntax, with the loop's locals by name, as `int`s. On the line of the
   first clause, `mfc --proofs` writes what they mean and their checks:
   - `f_while1_invariant(start, e)`: the invariants, of the locals' values in `e`, and every local in scope that the loop never
     assigns still as it was in `start`, where the loop started. `f_while1_measure(e)`: the `decreases` expression.
   - `f_while1_keeps`: a turn of the body keeps the invariant. With a measure, `f_while1_bounded`, the measure is not below 0
     where the invariant holds, and `f_while1_turn_ends`, a turn ends and takes the measure down.
   - From those, by the slice's rules: `f_while1_result`, where the loop ends the invariant holds and the test is false, and,
     with a measure, `f_while1_terminates`, the loop ends.

   **Nobody writes these proofs:** the prover's methods prove them, `strip`, `arith` with the loop's definitions, the labels and
   the slice's rules (with the grid rules below, in a function with an array), `split_ifs` on the body's `if`s where a turn has to
   be shown to end, then `algebra`. The prover refuses a fact a step closes without, so each `by` names only what its loop
   needs: the rules of the statements its body has (`runs_if` only with an `if`, `runs_skip` only with a `Skip`, `runs_call`
   only with a call), `update` where it assigns, `arith`, `fit` and `undefined_word` where it computes, `index_grid` where it
   reads an array, a count's `_next` where the invariant counts up to a local the body assigns, and the labels the invariant
   uses; `_bounded` takes no label. With an `if`, the rules come before `split_ifs`, and `update` and the arithmetic after. In
   a loop with a loop inside, the inner loop's start takes a count's `_zero` for a count only the inner invariant has, and the
   labels whose numbers the outer test compares with; its end takes `int_le_antisym` with the outer count's `_next`. So the invariant is checked where it is written: one that is false, or too weak to show itself
   kept, is refused at the line of the loop's first clause, with what was left to show. A proof about the function uses `_result`
   or `_terminates`, and shows the invariant where the loop starts. A clause on no loop is a compile error in every build.
   - **A loop inside a loop with an invariant** needs an invariant of its own, and a `decreases` if the outer loop has one. The
     outer body is then written as `Seq(pre, Seq(While(f_while2_test, f_while2_body), post))`: the assignments before the inner
     loop, a `for` loop's first statement among them, the inner loop, and the assignments after it, a `for` loop's update among
     them. Anything else, such as a loop inside an `if`, or an `if` next to the inner loop, is a compile error under `--proofs`.
     Loops are numbered in the order they start, so the outer one is `f_while1`. Its checks go on the line of the `}` that ends
     its body, after the inner loop's, which they use: `_keeps` takes the states before and after the inner loop from the body,
     and the inner loop's `_result` for what holds where it ends; `_turn_ends` shows the inner loop's invariant where it starts,
     takes its `_terminates`, and the assignments after it. The inner loop's invariant is about its own start, so the outer
     locals it never changes are equal there and at its end: what it says of them is what the outer loop knew.
6. **`make proofs`** runs `tools/proofs.py`: for each example with an item, `mfc --proofs`, then the prover in
   `build/proofs/NAME/`, with `HOLDIR` set and nanoFahr's prover at `PROVER`, by default `../nanoFahr/prover`. A failed proof
   fails, at its `.mfahr` line, with what is left to show. So does a theorem that rests on an oracle or an axiom.
   Each file is also written as a page to read, `build/proofs/NAME/NAME.html`: the program, line for line, with each line
   `mfc --proofs` wrote for folded under it, the checks of a loop's clauses included; each theorem with what it rests on and the
   definitions its statement uses; and each proof folded, opening to the goal before each step.

The theories a proof uses are in [`proof/`](../proof/README.md): `slice`, the meaning of the source, `runs env s env'`, and
`sliceRules`:

| | What it is |
|---|---|
| `runs_skip`, `runs_assign`, `runs_seq`, `runs_if` | `runs` taken apart one statement at a time |
| `while_rule` | A loop that runs to its end keeps any invariant its body keeps, and stops where its test is false |
| `while_terminates` | A loop ends, if each turn of its body ends, keeps the invariant and takes an `int` measure down, which the invariant keeps from going below 0 |
| `runs_deterministic` | A statement that ends ends in one place |
| `runs_call`, `call_ends`, `call_result`, `seq_runs`, `args_env_values` | A call taken apart; a theorem that the function ends used where it is called, and one about every end of it; a sequence through a state the proof names; the arguments' locals |
| `eval_index`, `index_in_range` | An element read: `Index` is `index` of the values, and inside an array it is that element |
| `is_grid`, `height`, `width`, `cell`, `index_grid` | A grid, such as a `u8[H][W]`: rows of numbers, each as wide as the first. A read inside it is `Num(cell(a, y, x))`, as a rewrite whose conditions `arith` decides from `is_grid` and the sizes |
| `row_nonzero`, `grid_nonzero`, with `_zero` and `_next` | How many cells are not 0: in row `y` before column `x`, and in the rows before `y`; `_next` adds one cell, or one row |
| `int_le_antisym` | `b <= a` makes `a <= b` the same as `a == b`: so where a loop that counts up to a bound ends, what the invariant says of the counter is said of the bound |
| `interp`, `runs_iff_interp` | An interpreter with fuel, proved equal to `runs` |
| `call`, `call_runs` | A function run on its arguments by the interpreter, every other local `Undefined`, which is what an `example` evaluates; and its result proved to be one `runs` gives |

## What `count` shows

Life's `count`, in `examples/life.mfahr`, counts the live cells of a `u8[H][W]` board, with a `for` loop over the rows and one over
the columns inside it. Its invariants go in the code: both loops say the board is a grid of `H` rows of `W`, and how far they are;
the outer one that `live` is `grid_nonzero(board, y, W)`, the cells not 0 in the rows before `y`, the inner one that it is that and
`row_nonzero(board, y, x)`, the cells before `x` in row `y`, and both that `live` stays small enough never to be `Undefined`.

Eleven theorems, proved by HOL4's kernel, with no oracle or axiom. Ten are the two loops' checks, with no proof written: the inner
loop's, as for `count_low`, and the outer one's, which go through the inner loop's `_result` and `_terminates`. The eleventh,
`count_correct`, is next to the code: on any board that is a grid of `H` by `W`, `count` ends and returns
`grid_nonzero(board, H, W)`, the number of its cells that are not 0. Weakening the inner bound to `live <= y * W` is refused at its
line, with what is left to show.

`examples/count_low.mfahr` has a call: `count_low_plus` calls `count_low` and adds 1. `count_low_plus_correct` uses
`count_low_correct` on the call's arguments, `call_ends` for the call, and `seq_runs` through the state after it.

## What `sum_to` shows

Six theorems, proved by HOL4's kernel, with no oracle or axiom, in the slice's meaning of the source. Five are the loop's checks,
generated from its clauses and proved with no proof written: the invariant is kept, including `2 * total == i * (i + 1)`, which
needs `algebra` for `2 * (t + i + 1) == (i + 1) * (i + 2)`, and `arith` for the bounds that keep every sum from being
`Undefined`; and `n - i` goes down to an end. The sixth, `sum_to_correct`, is the only proof written: for every `n` from 0 to
999999, `sum_to` ends and returns `t` with `2 * t == n * (n + 1)`. It shows the invariant where the loop starts, takes
`sum_to_while1_terminates`, and reads off where the loop ends: `i` is not below `n` and at most `n`, so it is `n`. With
`runs_deterministic`, it has no other end. Changing the invariant's equation to `2 * total == i * i` is refused at line 8.

The example runs `sum_to(10)` and `sum_to(0)` by evaluation. Its bound is the label `LIMIT`, a `num`, which the theorem uses as
`to_int(LIMIT)`.

`examples/count_low.mfahr` counts how many of `0 .. n - 1` are below 500: a loop whose body has an `if`. Its checks go through the
same way, the `if` split into its two cases, and `count_low_correct` proves it ends with a count from 0 to `n`.

**What this proves, and what it does not.** A theorem about `sum_to_body` is about what the source means, in the slice's
semantics. It is not about the bytes `mfc` produces. Those come from `gen.c`, which is not proved, and the slice's own compiler is
a different one. The link to the machine comes with step 5 of [the proof plan](../proof/README.md). `mfc`'s translation of a
function into the slice's tree is C, and is trusted the way a parser is: the tree is in the `.fp` file for a reader to compare,
and `tests/proofs.py` checks it on a set of functions.

## What is left

- **Where the loop starts:** that the invariant holds there is still shown by the proof that uses the loop.
- **Nested loops of other shapes:** an inner loop inside an `if`, or next to an `if`, in a loop with an invariant.
- **Arrays that change,** `edit` borrows and local arrays, so that Life's `step` can be stated; and arrays of other types than `u8`.
- **Calls inside expressions,** and the checks of a loop whose body calls: they have only `runs_call`, not the function's theorem.
- **The compiler:** the slice's own compiler, and `compiled_program_correct`, compile no array read and no call.
