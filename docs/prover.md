# Proofs in mfc

**Status: built, 2026-11-20.** `mfc --proofs` and `make proofs` work, loop invariants and measures written in the code are
checked, and `examples/sum_to.mfahr` is proved: it ends, and returns what it should. The first form of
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
   declaration takes the next number. A function is in the slice if it returns `i64`, takes `i64` by value, ends with one `ret`
   of a value, and uses only declarations of `i64` with a value, assignments to locals, `++`, `--`, `if`, `while`, `for` and
   blocks, with `+ - *` of numbers and locals, and `<`, `>` and `==`. A range type, as in `i64 in 0..1000000 n`, is allowed: the
   checker proves it wherever it is written, so it changes nothing about what the body does. A parameter's range is what a
   theorem about the function takes as a requires. Each function left out is named on stderr, with why.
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
   the slice's rules, `split_ifs` on the body's `if`s where a turn has to be shown to end, then `algebra`. The prover refuses a
   fact a step closes without, so each `by` names only what its loop needs: the rules of the statements its body has (`runs_if`
   only with an `if`, `runs_skip` only with a `Skip`), `update` where it assigns, `arith`, `fit` and `undefined_word` where it
   computes, and the labels the clauses use; `_bounded` takes only the measure's labels. With an `if`, the rules come before
   `split_ifs` and `update` and the arithmetic after. So the invariant is checked where it is written: one that is false, or too weak to show itself kept,
   is refused at the line of the loop's first clause, with what was left to show. A proof about the function uses `_result` or
   `_terminates`, and shows the invariant where the loop starts. A clause on no loop is a compile error in every build; one on a
   loop with a loop inside it is refused, as not checked yet.
6. **`make proofs`** runs `tools/proofs.py`: for each example with an item, `mfc --proofs`, then the prover in
   `build/proofs/NAME/`, with `HOLDIR` set and nanoFahr's prover at `PROVER`, by default `../nanoFahr/prover`. A failed proof
   fails, at its `.mfahr` line, with what is left to show. So does a theorem that rests on an oracle or an axiom.

The theories a proof uses are in [`proof/`](../proof/README.md): `slice`, the meaning of the source, `runs env s env'`, and
`sliceRules`:

| | What it is |
|---|---|
| `runs_skip`, `runs_assign`, `runs_seq`, `runs_if` | `runs` taken apart one statement at a time |
| `while_rule` | A loop that runs to its end keeps any invariant its body keeps, and stops where its test is false |
| `while_terminates` | A loop ends, if each turn of its body ends, keeps the invariant and takes an `int` measure down, which the invariant keeps from going below 0 |
| `runs_deterministic` | A statement that ends ends in one place |
| `interp`, `runs_iff_interp` | An interpreter with fuel, proved equal to `runs` |
| `call`, `call_runs` | A function run on its arguments by the interpreter, every other local `Undefined`, which is what an `example` evaluates; and its result proved to be one `runs` gives |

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

- **Invariants on nested loops,** whose outer check needs the inner loop's `_result`: refused for now.
- **Where the loop starts:** that the invariant holds there is still shown by the proof that uses the loop.
- **Calls and arrays in the slice,** so that Life's `count` can be stated. That is HOL work in `proof/`, then `mfc`'s translation.
