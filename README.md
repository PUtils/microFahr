<h1><img src="docs/logo/microfahr.svg" alt="microFahr" height="64"></h1>

> **Work in progress — not finished.** microFahr is under active development and is tested, not yet proved. Its language and compiler are still changing, there are known gaps, and it is not ready for production use. It is public so the work can be followed and built on as it develops.

The first thin slice of Fahr: a small language that compiles to [nanoFahr](https://github.com/PUtils/nanoFahr).
It compiles real programs, and it is tested, not yet proved. See [the design](docs/design.md).

```bash
mfc examples/life.mfahr -o life
./life
```

`life` is an ordinary executable: your program, plus nanoFahr's machine to keep it in its sandbox. It needs nothing else to run. `examples/fire.mfahr` builds the same way and opens a window.

**In a web page:** `mfc examples/life.mfahr --target web -o out` writes `out/index.html`, `out/life.wasm` and `out/coi.js`. Serve
the directory, for example with `python3 -m http.server -d out`, and open it: the program prints into the page, and a window is a
canvas. The machine in the page is nanoFahr's proved runner, compiled to WebAssembly in the logic: nanoFahr's `nfrun_file_correct`
is about the bytes of `life.wasm`. It runs in a web worker, which needs the page to be cross-origin isolated; `coi.js` sees to
that where the server does not. `--web jspi` runs it on the page instead, through JavaScript Promise Integration, in the browsers
that have it. `--web c` builds the earlier page, with nanoFahr's C VM, tested and not proved. A proved page never falls back to
the C VM: in a browser that cannot run it, it says so.

**On Plan 9:** `plan9/` builds `mfrun` for 9front with its own compilers. It runs bytecode from `mfc --nfb` and puts a program's window
in a rio window. The machine is again nanoFahr's C VM, tested and not proved. See [docs/plan9.md](docs/plan9.md).

**In TempleOS:** `mfc --nfb` bytecode runs there, windows included, on nanoFahr's VM translated into HolyC: see
[host/templeos](host/templeos/README.md).

## Building

It needs [nanoFahr](https://github.com/PUtils/nanoFahr) beside this repository, or `NANOFAHR=path`, clang, a static raylib, in `RAYLIB=path`, by default `/opt/homebrew`, and
a clang with the WebAssembly target and linker for the C web runner, `WASM_CC`, by default emscripten's. The proved web runner is nanoFahr's `hol/wasm/runner/nfrun.wasm`. `make test` also needs Google Chrome, or `CHROME=path`, and node, to run the web pages.
`mfc` is built with CompCert by default, as release builds are. Without it, `make CCOMP=clang` builds it with clang.
The machine in every program is nanoFahr's runner, `hol/vm/nfrun.pnk`: its loader and its VM, proved in HOL4. When nanoFahr has built
`hol/vm/compiled/nfrun_compiled.S`, the Arm64 code it compiles in the logic and proves with `nfrun_compiled_correct`, that is the code used.
Otherwise pass `CAKE=path`, the directory holding CakeML's `cake` (the `v3479` release for Arm64), and it compiles the same Pancake.
`host/mfrun.c` is the runner's C side, which reads the bytecode out of the executable and answers its host calls; it is not proved. `build/mfc` is then one file you can put anywhere. `make install PREFIX=/opt/homebrew` puts it and its manual page on your path, so `mfc` and `man mfc` work.

```bash
make test
```

**Proofs in programs:** a `.mfahr` file can hold `spec`, `theorem` and `example` items next to its code, checked by HOL4's kernel through
nanoFahr's prover. `make proofs HOLDIR=path` checks those in `examples/`, with the prover at `PROVER=path`, by default `../nanoFahr/prover`.
`examples/sum_to.mfahr` proves what a loop computes. See [docs/prover.md](docs/prover.md).

**Documentation:**
- [The language reference](docs/reference/README.md): a page for every keyword, type, operator and host call.
- [The compiler's functions](docs/internals/README.md), generated from the source.
- [The design](docs/design.md): why the language is the way it is.
- [Proofs in programs](docs/prover.md): `mfc --proofs`, `make proofs`, and what a proof about a function means.
- [On Plan 9](docs/plan9.md): `mfrun` for 9front, and a window in rio.

`tests/check_reference.py` fails the build if a page is missing or an example stops doing what it says.

The compiler is C, built with CompCert by default; the runner's C side is built with clang, as the compiled runner is assembled. **Every function has a cppreference-style block** above it, with its
name, synopsis, description, parameters and return value, and errors and an example where they apply.
`tests/check_docs.py` fails the build if one is missing, or its synopsis has drifted from the code.
