# Proofs in mfc

**Status: built, 2026-11-20.** `mfc --proofs` and `make proofs` work, and `examples/sum_to.fahr` is proved: it ends, and returns
what it should. The first form of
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
    while (i < n) {
        i = i + 1;
        total = total + i;
    }
    ret total;
}

example {
    assert call(sum_to_body, sum_to_result, [Num(10)], 100) == Some(Num(55));
}

theorem sum_to_sums(fn(num) -> value env, fn(num) -> value env', int n)
    requires env(0) == Num(n)
    requires 0 <= n and n < 1000000
    requires runs(env, sum_to_body, env')
    ensures  exists int t where eval(env', sum_to_result) == Num(t) and 2 * t == n * (n + 1)
{
    ...
}
```

## How it works

1. **`mfc` takes the items out before it lexes.** An item starts with `spec`, `theorem` or `example` at the start of a line,
   outside any braces, and ends at the next line that starts with `}`. Its text becomes spaces, so the program's lines do not
   move. A file with items compiles to the same bytes as without them, and `tests/proofs.py` checks that it does.
2. **`mfc --proofs out.fp file.fahr`** writes the items to `out.fp`, each on its own lines, with the `//` comment just above
   each. Every other line is empty, apart from what the next two points put there. So an error the prover reports at
   `out.fp:42` is about line 42 of the `.fahr` file, and `make proofs` reports it so. Line 1 starts with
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
5. **`make proofs`** runs `tools/proofs.py`: for each example with an item, `mfc --proofs`, then the prover in
   `build/proofs/NAME/`, with `HOLDIR` set and nanoFahr's prover at `PROVER`, by default `../nanoFahr/prover`. A failed proof
   fails, at its `.fahr` line, with what is left to show. So does a theorem that rests on an oracle or an axiom.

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

Five theorems, proved by HOL4's kernel, with no oracle or axiom, in the slice's meaning of the source:

- `sum_to_sums`: for every `n` from 0 to 999999, if `sum_to`'s body runs to its end, it returns `t` with
  `2 * t == n * (n + 1)`. Three steps around `while_rule` and an invariant. Its loop turn is `sum_to_turn`, which needs
  `algebra` for `2 * (t + i + 1) == (i + 1) * (i + 2)` and `arith` for the bounds that keep every sum from being `Undefined`.
- `sum_to_ends`: for the same `n`, the body ends. `while_terminates` with the same invariant, less its equation, and the measure
  `sum_to_left`, `n - i`; its turn is `sum_to_turn_ends`, which shows the turn's end state and that `n - i` goes down.
- `sum_to_correct`: the two together. It ends, and what it returns is `t` with `2 * t == n * (n + 1)`. With
  `runs_deterministic`, it has no other end.

The example runs `sum_to(10)` and `sum_to(0)` by evaluation.

**What this proves, and what it does not.** A theorem about `sum_to_body` is about what the source means, in the slice's
semantics. It is not about the bytes `mfc` produces. Those come from `gen.c`, which is not proved, and the slice's own compiler is
a different one. The link to the machine comes with step 5 of [the proof plan](../proof/README.md). `mfc`'s translation of a
function into the slice's tree is C, and is trusted the way a parser is: the tree is in the `.fp` file for a reader to compare,
and `tests/proofs.py` checks it on a set of functions.

## What is left

- **The loop `invariant` of the design,** written in the code and checked, instead of stated in a proof's lemma call.
- **Labels are `num`:** a label used with an `i64`'s value in a theorem needs a conversion the prover does not have yet. So
  `sum_to` writes its bound as a number.
- **Calls and arrays in the slice,** so that Life's `count` can be stated. That is HOL work in `proof/`, then `mfc`'s translation.
