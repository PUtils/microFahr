<h1><img src="../docs/logo/microfahr-mark.svg" alt="" height="32"> Proving MicroFahr</h1>

**Decided 2026-11-05: the compiler is proved in HOL4 and built with CakeML.** Everything it says a program means becomes a theorem, not a
promise from tested code. Fahr extends the same definitions, so that ENOUGH!, written in Fahr, can be proved on top of them.

## Status: one slice, proved

`sliceScript.sml` is a trial: signed 64-bit arithmetic with `Undefined`, locals, `if` and `while`, read-only arrays and calls. It holds a
copy of the part of nanoFahr's machine it needs, the meaning of the source, a compiler, and `compiled_program_correct`: a program that runs to
its end, compiled and started with its locals in place, reaches the end of its code with every local holding what the source says. No axioms,
no `cheat`. An array is a value, `Arr` of its elements, so a `u8[H][W]` is held by one local, and `Index a i` reads an element, `Undefined`
outside the array. `Call x b r args` runs a function's statements `b` on its arguments' values, with `args_env`, and puts its result `r` in
`x`. The compiler compiles neither, so `compiled_program_correct` is about programs with none.

`sliceRulesScript.sml` is what proofs in programs use, through `mfc --proofs` and `make proofs` (see [docs/prover.md](../docs/prover.md)):
`runs` taken apart one statement at a time, `while_rule` for a loop with an invariant, `while_terminates` for one that ends by a measure,
`runs_deterministic`, rules for a call (`runs_call`, `call_ends`, `call_result`) and for reading arrays and grids (`index_grid`,
`row_nonzero`, `grid_nonzero`), and `interp`, an interpreter with fuel proved equal to
`runs`, which an `example` runs by evaluation. It builds on plain HOL4 in seconds.

`cakeml/sliceProgScript.sml` turns the compiler into a CakeML program. It is in a directory of its own because it needs CakeML's basis heap,
and theories built on that heap load all of CakeML's basis. It was compiled by CakeML's verified compiler to a native arm64 program on
macOS, whose output ran on `nfrun` and gave the right answer.

What the slice leaves out, all of it needed: fuel, byte encoding, locals in memory, compiling calls and array reads, arrays that change, the
checker, programs that do not end, the text the compiler prints, and a theorem joining the translation to the compiled binary.

## Tools, pinned

The versions have to match: a CakeML release binary rejects programs printed by a different CakeML source.

| Tool | Version |
|---|---|
| Poly/ML | 5.9.2, Homebrew |
| HOL4 | `1fd05b51725df8a16a10a3ec39f78e8e6f895200` |
| CakeML source | `v3479`, `e8eca63` |
| CakeML compiler | the `v3479` release, `cake-arm8-64.tar.gz` |

HOL4 takes about 15 minutes to build, and CakeML's `basis` about 35 more, with up to 16 GB of memory.

```bash
export HOLDIR=path/to/HOL CAKEMLDIR=path/to/cakeml
$HOLDIR/bin/Holmake sliceRulesTheory               # the semantics and the rules, plain HOL4
(cd cakeml && $HOLDIR/bin/Holmake sliceProgTheory)  # the CakeML translation
```

## The plan

1. **Settle the language** where it is still open, starting with a checked option for unsigned arithmetic. Proofs are expensive to redo.
2. **nanoFahr itself is rewritten in HOL4,** decided 2026-11-06, with its VM in Pancake. Done: the machine is `hol/machineScript.sml`, and
   the VM and runner are proved against it. The compiler's theorem can now target the real machine, not a copy.
3. **Define MicroFahr formally:** values, `Undefined`, wrapping, memory, pointer generations, calls, hosts. The reference pages become
   statements about this definition.
4. **The checker in HOL4,** with soundness: an accepted program never reads an index out of range, a dead pointer, or an unproved value.
5. **The generator in HOL4,** with correctness, down to the machine's bytes.
6. **The lexer and parser in HOL4.**
7. **Build `mfc` with CakeML.** The C compiler stays until then, and after as a second implementation to compare against.

The runner's C side and the window host stay in C. The machine inside the runner is nanoFahr's HOL4 one: `hol/vm/nfrun.pnk`, its loader
and VM, as the Arm64 code `nfrun_compiled_correct` is about, or compiled by `cake` where nanoFahr has not built that.
