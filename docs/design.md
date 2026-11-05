# MicroFahr

**Status: a first draft, for discussion. Nothing is built.** The syntax is illustrative. Decisions already
made are marked, and the rest are proposals.

MicroFahr is the first thin slice of [Fahr](https://github.com/PUtils/nanoFahr/blob/main/docs/roadmap.md): a small language, compiled to `.nfahr`, to find out what real
code needs. Everything valid in MicroFahr should stay valid in Fahr.

## Decided

- **The compiler is written in C and built with CompCert,** which removes the trusting-trust gap the rest
  of the project closes. It is not verified itself at first. A bug makes a wrong program, not an escape.
- **`Undefined` is a reserved value,** as NaN and infinity are for floats, with `cadd`, `csub` and `cmul` in nanoFahr.
- **MicroFahr is its own repository,** tagged separately from nanoFahr.
- **First programs:** Conway's Game of Life, then [`rust_fire`](https://github.com/vyavdoshenko/rust_fire),
  which also gives a direct comparison with Rust on the same program.
- **Every function is marked,** and unmarked is a compile error. MicroFahr has only `ngc`.
- **`global { }` once per project,** in any file, run first, top to bottom. Integer types state their width.

## The language

```
struct Point {
    i64 x;
    i64 y;
}

global {
    ngc i64 width = 320;
}

ngc i64 add(read Point p) {
    return p.x + p.y;
}

ngc void move(edit Point p, i64 dx) {
    p.x = p.x + dx;
}

ngc i64 main() {
    u8[256] table;
    i64 sum = 0;
    for (i64 i = 0; i < 256; i = i + 1) {
        sum = sum + table[i];
    }
    if (sum is Undefined) {
        return 1;
    }
    return sum;
}
```

| Part | In | Out, until Fahr |
|---|---|---|
| Types | `i32`, `i64`, `u8`, `u16`, `u32`, `u64`, `f64`, `bool`, `void` | `f32`, strings as a type |
| Data | Structs and fixed-size arrays, inline, as values | Pointers, slices, unions |
| Functions | Values by default, borrows with `read` and `edit` | Generics, function pointers, closures |
| Control | `if`, `while`, `for`, `return`, `break`, `continue` | `switch`, exceptions |
| Memory | Stack and globals only | `gc`, heap, `defrag()`, arenas |
| Outside | Host calls through capabilities | C libraries, threads, SIMD |

No heap means no pointers are needed yet, and neither are generations. That removes the largest open questions
from this slice, which is the point of it.

## `Undefined` as a reserved value

**The value.** For `i64`, the reserved value is -2^63, which leaves a symmetric range, so negating never
overflows. `i32` reserves -2^31, and `i16` and `i8` likewise.

**Unsigned types have no spare value** unless one is given up. `u8` needs all 256 for bytes and pixels, and
`rust_fire`'s temperatures use them. **Proposal: unsigned types wrap, and have no `Undefined`,** as they are for
bytes, hashes and addresses. Signed types are the checked ones.

**One reason, not three.** A rational can say why, because it has a free pattern. A reserved integer holds only
the fact.

**The instructions.** `cadd`, `csub` and `cmul` give the result, or `Undefined` if an input already is it or the result
does not fit, so a checked operation is one instruction with no branch, and `Undefined` spreads as NaN does. Plain `add`
keeps wrapping, for hashes and addresses. They cover 64 bits. `i32` still needs a design: either a width in the instruction,
or holding `Undefined` as the 64-bit word in registers and checking the range on the way down to 32 bits.

**Handling.** The compiler knows statically which expressions can be `Undefined`, and refuses to let one reach an output,
an array index or a condition unchecked. `x is Undefined` is the test. A short early exit keeps this from nesting:

```
i64 v = parse(s) else { return 0; }
```

`skip` is the short form, which a config can forbid.

## How it compiles

**Registers.** `r0` returns, `r1` to `r5` are arguments, `r6` to `r11` are temporaries, `r12` holds constants, `r14` is the stack
pointer and `r15` the return address.

**Stack.** At the bottom of memory, growing down, so overflow traps `MemFault` with no check in the function. It
[works today](https://github.com/PUtils/nanoFahr/blob/main/docs/design/what-fahr-needs.md).

**Globals.** In the data section, at fixed addresses. Constant initial values only.

**A value bigger than a register** is passed by address, the callee copies if it needs to, and a returned struct goes through
a hidden address. Borrows are addresses, whose lifetime the compiler checks.

**Modules.** The compiler sets `f64` when a program uses a float. `nfas` already does this.

**The first compiler is simple on purpose:** source to `.nfahr`, one pass over the tree, little optimisation. It is a
tool for finding out what is needed, not the final compiler.

## Showing a program's output

Host calls are written as declared capabilities:

```
host i64 print(read u8[] text) = 1;   // capability 1
```

**Life** only needs text output, which `nfrun`'s capability 1 already provides.

**The fire needs a window.** The program fills a framebuffer in its own memory and hands it to a display capability
through `hostio`. That lives in a separate small host, so a window library is not a dependency of `nfrun`. A frame is
320 x 200 x 4 bytes, so `io_cap` must be about 256 KB, or the host takes it a row at a time. **Randomness** is a small
generator in the program itself, so the same seed gives the same fire on every machine.

**Rough budget, not measured.** The fire is about 900,000 instructions a frame, which on `nf_step` is about 12 ms against 16.7 ms
for 60 frames a second.

## Open questions

1. **How `i32` and narrower widths are checked,** as above.
2. **Is `u8 + u8` a `u16`,** or does a programmer convert explicitly? `rust_fire` converts, and explicit fits Fahr's stance.
3. **How do widths mix?** Proposal: no implicit conversions at all, with `as` written out.
4. **Do floats get checks?** They already have NaN. Proposal: `f64` keeps its own rules, as the design says.
5. **Files.** `.fahr` and `.ifahr` are decided. Whether MicroFahr needs imports, or one file is enough for the first programs.
6. **Do `for` loops need bounds checks** when the compiler can see the range? Removing them is the first optimisation worth having.
