# Proofs in mfc: a proposal

**Status: proposal, 2026-11-19. Nothing built here; three decisions are open, at the end.**

nanoFahr's [prover design](https://github.com/PUtils/nanoFahr/blob/main/docs/design/prover.md) wants proofs about programs to
live in the program: `spec` functions, `theorem` blocks and `example` blocks next to the code, with the language's semantics as
definitions (its step 7). Its first slice is built, in nanoFahr's `prover/`: a surface language in Fahr's brace style, a parser
and printer, and an elaborator to HOL4 terms and tactics, so HOL4's kernel checks every theorem. It ported nanoFahr's
`isolationScript.sml` and states the same theorems exactly. This page is how `mfc` could use it, in the smallest form that is
still useful.

## What exists to build on

- **The prover** reads `.fp` files: `import`, `spec`, `theorem`, `example`. It elaborates specs, theorems and examples. It
  parses programs with `ensures` and loop `invariant`s, and refuses to elaborate them.
- **A semantics of a slice of microFahr,** in [`proof/sliceScript.sml`](../proof/sliceScript.sml): `i64` values with
  `Undefined`, numbered locals, `+ - *`, `<` and `==`, `if` and `while`, as the relation `runs env st env'`, with a compiler
  and `compiled_program_correct`. It is built with the same HOL4 commit as nanoFahr, `1fd05b5`, so the prover can import it.
- **`mfc`** compiles the whole language with its own lexer, in C. Its lexer would not read the prover's text: `'a` would start a
  character, and `my-value` is one name.

## The proposal

1. **`mfc` accepts top-level `spec`, `theorem` and `example` items** in a `.fahr` file. It finds each by its keyword and its
   matching brace, before lexing, and blanks it out of what it compiles, so line numbers do not move. Nothing about the
   program changes: a file with these items compiles to the same bytes as without them.
2. **`mfc --proofs out.fp`** writes those items to `out.fp`, every other line left empty, so an error the prover reports at
   `out.fp:42` is about line 42 of the `.fahr` file. It adds `import slice;` at the top.
3. **Functions inside the slice are written into `out.fp` as data:** each `i64` function using only locals, `+ - *`, `<`,
   `==`, `if`, `while` and a final `ret` becomes `spec stmt f_body() { return Seq(Assign(0, Const(0)), While(...)); }`, the
   slice's own syntax tree. A theorem is then about what the function means:

   ```
   i64 sum_to(i64 n) {
       i64 total = 0;
       i64 i = 0;
       while (i < n) { i = i + 1; total = total + i; }
       ret total;
   }

   theorem sum_to_sums(fn(num) -> value env, fn(num) -> value env', int n)
       requires env(0) == Num(n)
       requires 0 <= n and n < 1000
       requires runs(env, sum_to_body, env')
       ensures  exists int t where env'(1) == Num(t) and 2 * t == n * (n + 1)
   { ... }
   ```

   `mfc` decides which functions are in the slice, and says so for each one it leaves out.
4. **`make proofs`** runs `mfc --proofs` on each example and hands the result to the prover, with nanoFahr beside this
   repository, as the build already expects. A failed proof fails the build, at the `.fahr` line.

**What this proves, and what it does not.** A theorem about `sum_to_body` is about what the source means, in the slice's
semantics. It is not about the bytes `mfc` produces: those come from `gen.c`, which is not proved, and the slice's own compiler is
a different one. The link to the machine comes with step 5 of [the proof plan](../proof/README.md). Until then a theorem says
what the source means, which is already more than a test says. And `mfc`'s translation of a function into the slice's tree is
C, so it is trusted the way a parser is: the printed tree is in `out.fp` for a reader to compare.

**What it needs that is not there:** an executable form of `runs`, so `example` blocks can run a function by evaluation (a
fuel-bounded interpreter, proved equal to `runs`), and a Hoare-style rule for `while`, so the loop `invariant` of the design
can be checked instead of proved by hand each time. Both are HOL work in `proof/`.

## Open decisions

1. **How much of microFahr's semantics.** (a) The slice as it is: `i64`, locals, `if`, `while`, nothing else. Small, and it
   exists. (b) The slice grown first to calls and arrays, so the design's own example, Life's `count`, can be stated; weeks of
   HOL work before anything is usable. (c) No semantics yet: `spec`, `theorem` and `example` live next to the code and are
   checked, but cannot mention it. Plumbing only. **Recommended: (a).**
2. **What `mfc` emits.** (i) A `.fp` file for nanoFahr's prover, which stays in nanoFahr. (ii) The prover moved to a repository
   of its own, which both import. (iii) HOL4 script directly, without the prover's syntax. **Recommended: (i)** now, and (ii) when
   Fahr needs it too.
3. **Labels.** Proofs about Life need `W` and `H`. (a) Each label with a number for its value becomes `spec num W() { return 16; }`
   in `out.fp`, so a theorem uses the same name. (b) Labels are not visible in proofs. **Recommended: (a).**
