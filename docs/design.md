<h1><img src="logo/microfahr-mark.svg" alt="" height="32"> MicroFahr</h1>

**Status: the compiler runs real programs, but it is tested, not proved.** Two programs were written first, and the language was
worked out from what they asked for: [Life](../examples/life.mfahr) and [the fire](../examples/fire.mfahr). Life was
also [compiled by hand](../examples/life.nfahr), run on nanoFahr, and matched an independent simulation: all four
generations, exit code 5.

MicroFahr is the first thin slice of [Fahr](https://github.com/PUtils/nanoFahr/blob/main/docs/roadmap.md): a small language,
compiled to `.nfahr`, to find out what real code needs. Everything valid in MicroFahr should stay valid in Fahr.

**A minimal core, like a smaller C.** Memory is managed by hand, and `gc` and `ngc` are not written: they wait for Fahr. No threads.
No C functions, which also wait for Fahr. Linking stays simple. It does need input and output, and a rudimentary UI, so that it can run real small programs.

## Decided

- **The compiler is written in C and built with CompCert,** which closes the trusting-trust gap the rest of the
  project closes. It is not verified itself at first. A bug makes a wrong program, not an escape.
- **`Undefined` is a reserved value,** as NaN and infinity are for floats, with `cadd`, `csub` and `cmul` in nanoFahr.
- **First programs:** Conway's Game of Life, then [`rust_fire`](https://github.com/vyavdoshenko/rust_fire), which also gives a
  direct comparison with Rust on the same program.
- **Manual allocation only,** with `gc` and `ngc` hidden until Fahr. Fahr will require them, so a function moving to Fahr gains a marker.
- **`global { }` once per project,** in any file, run first, top to bottom. Integer types state their width.
- **Its own repository,** tagged separately from nanoFahr.
- **An array index not proved in range is a compile error.**

## Proposed: handling Undefined

A signed integer or a pointer can hold `Undefined`, and **the compiler tracks what is proved through the code**, with no marker in the types. There is no
runtime tag either, since `Undefined` is a reserved value. Unsigned types have no `Undefined`: their arithmetic has to be proved not to wrap, unless it is `modulo`.

**Signed arithmetic spreads it,** using `cadd`, `csub` and `cmul`, with no check and no branch:

```
i64 total = 0;
for (i64 i = 0; i < n; i++) {
    total = total + values[i];
}
```

**A value has to be proved before it is used.** A condition, an array index and a host call's argument all need a value that is not `Undefined`, and it is a
compile error otherwise. There are three ways to prove one:

```
if (total is Undefined) { ret -1; }   // proved from here on

i64 t = total else { ret -1; };       // the same, without nesting

i64 t = total skip;                      // or give Undefined to the caller
```

That is what "Fahr forces you to handle it" means here, and the cost is one test, where the value is used, rather than one per operation.

**What counts as proved:** a literal, a value after one of those tests, a counter in a loop the compiler recognises, and arithmetic on proved values when
their ranges show it cannot overflow, and anything read from a [range type](reference/range.md). **What does not:** a function's parameters and results,
and signed array elements and struct fields, unless their type is a range, since any of them could hold `Undefined`. So a function that uses a plain
parameter in a condition has to test it first.

**A range type, `i64 in 0..100`, is how a proof crosses a call or goes into memory.** It is never `Undefined` and always inside its range, so
reading one is proved. Every write to one has to be proved inside the range: a parameter at each call, a result at each `ret`, an element or a field
at each store. That is one check where the value is made, rather than one at every use. The rule is a refinement of the type, as in SPARK or Liquid
Haskell, kept small: the ends are constants, a range cannot be `modulo`, and memory that starts cleared needs 0 inside the range. Through `edit`
and pointers a range has to match exactly, since writes go through them; a `read` borrow may be wider. Hosts cannot use them, as a host writes
memory the checker does not see.

## Proposed: loops carry ranges

Loops are C-style, and the compiler recognises the common shape. Life's neighbours made this necessary:

```
for (i64 y = 1; y < H - 1; y++) {
    for (i64 x = 1; x < W - 1; x++) {
        u8 n = from[y - 1][x - 1] + from[y - 1][x] + ...
```

Without it, `y - 1` would not be proved, and every neighbour would need handling. For `for (T i = a; i < b; i++)`, with constants or already-proved
bounds, and with `i` not changed in the body, the compiler knows the range of `i`, tracks it through `+`, `-` and `*` with constants, and so
knows `y - 1` is a number inside the array, with **no overflow check and no bounds check**. The same goes for counting down, with `i >= a` and `i--`.
Any other `for` is allowed and works, but proves nothing about `i`, so its uses have to be handled. This belongs in the first compiler.

**An index the compiler cannot prove in range is a compile error.** There is no hidden check, and no surprise stop at
runtime. When an index really does depend on data, the programmer writes the test, and the compiler learns the range from it:

```
i64 i = next_index();
if (i in 0..W) {
    line[i] = '#';    // proved here
}
```

So the first compiler's range tracking also has to learn from conditions, not only from loops. Where it is not clever enough
for correct code, the program does not compile until the check is written out, which is the intended trade.

## The language

| Part | In | Out, until Fahr |
|---|---|---|
| Types | `i8` to `i64`, `u8` to `u64`, `f64`, `bool`, `void` | `f32`, a string type |
| Data | Structs and fixed-size arrays, inline, as values. `T *` | Pointer arithmetic, casts between pointers and integers, unions |
| Functions | Values by default, borrows with `read` and `edit`. An unsized `read u8[]` borrow also carries its length | Generics, function pointers, closures |
| Control | `if`, `while`, C-style `for`, `++` and `--`, `ret`, `break`, `continue`, `else`, `skip` | `switch`, exceptions |
| Constants | Labels | `const` |
| Memory | Stack, globals, and `alloc` and `free` | Garbage collection, `defrag()`, arenas |
| Outside | `host` declarations naming a capability | C functions, threads, SIMD |

**Names** use English letters, digits after the first character, `_` and `-`, and anything else is a compile error. A `-` continues a name only when a
letter or `_` comes right after it, so `x-1` is a subtraction and `my-value` is one name, and `a - b` needs its spaces.

**Conditions** have two spellings, `or` `and` `not`, and `|` `&` `!`, which mean the same. There are no bitwise operators, so no `^`, `<<` or `>>`.
Fahr adds bitwise operators, and implication and equivalence, `=>` and `<=>`.

**`++` and `--` are statements,** before or after the name, and not part of an expression, so `a[i++] = i++` is never a question. On a signed variable they
follow the same rule as any addition: the result is not proved, unless the compiler knows the range, as in a `for`.

**No implicit conversions.** `as` or a C-style cast is always written, as the fire's `heat[y][x] as u16` shows, and `(u16)heat[y][x]` means the same. To an unsigned type it keeps the
low bits. To a signed type it gives `Undefined` if the value does not fit.

**Words, not symbols, for `and`, `or` and `not`,** and conditions must be `bool`, so `if (n)` is an error.

## Manual allocation

```
u8[] * buffer = alloc<u8>(1024) else { ret 1; };
if (i in 0..buffer.len) {
    buffer[i] = 7;
}
free(buffer);
```

`alloc<T>(count)` gives a `T[] *`, or `Undefined` if it fails, so there is no null. An array pointer knows its length. The allocator is code the compiler adds, not
MicroFahr, which has no way to name a raw address. It runs inside the sandbox like everything else.

**Blocks.** Power-of-two sizes, each with a free list, on top of a bump pointer. A block is 16 bytes of header (size, generation, length) and never moves, splits or merges,
which is what makes the header trustworthy: a stale pointer's header is still a real header. The cost is that up to half a block is wasted, and freed room only serves its own size.
There is no pointer arithmetic, and no casting to or from integers. Pointers are spelled as in C, with `*` and `&`, and `ptr` and `adr` mean the same. `&` only takes a global's address, as a local's could outlive it.

**A dead pointer.** A pointer's top 16 bits hold a 15-bit generation, and `free` raises the one in the header, which kills every copy. Generation 0 is a pointer to a global, which never dies. A
word of 0, what a cleared pointer holds, counts as `Undefined`. A block whose generation reaches the top is never used again, rather than wrapping round to a value an old pointer holds.

Fahr's design says using a dead pointer gives `Undefined`. But a `u8` has no `Undefined` to give. So use the same rule as for array indexes, and make it a proof:

```
Point * p = find_point();
if (p is Undefined) { ret 1; }   // this test compares the generation
p.x = 1;                            // proved alive here
p.y = 2;
```

**Nothing is freed while it is borrowed.** The compiler sees every call in a program, so it knows which functions could free something. One of those cannot take a borrow of what a pointer points at, as with `print(*p)`, and a call or an index in the same statement cannot free what that statement is using. So the question never reaches runtime, at no cost.

The generation is compared once, at the test, and not on every use. Each use only strips the generation, three instructions. A pointer used without stripping is out of bounds, so forgetting traps. Anything that could free it, a call or a `free`, ends the proof.
A loop over a pointer tests once, before it starts.

## Initial values

**Reading a variable with no value is a compile error.** It has a value once something has written it on every path there. A local array or struct has to be given
its value whole, with `= 0` or another of the same type, as tracking elements is not possible in general. `= 0` costs clearing it. Globals start cleared, and so does `alloc`.

## Labels

A label is the analog of C's `#define`: `@NAME`, then its value in parentheses, and every later `NAME` is replaced by it as soon as the
compiler sees it. The value can be a number, an expression or any code, and can span lines. There is no `const`, which may return in Fahr.

```
@WIDTH (320)
@AREA (WIDTH * 200)
@THREE_TIMES (for (i64 i = 0; i < 3; i++))

THREE_TIMES {
    print(line);
}
```

A label takes no arguments, and it replaces tokens, not text, so it cannot paste part of a word.

**The parentheses remove C's trap.** A value that is an expression stays grouped, so after `@SUM (1 + 2)`, `SUM * 3` is 9. A value that is code is
used as written, without them. Code means it starts with a keyword, a type or a brace, or holds an `=` or a `;` at its top level.

**A label cannot break the language.** It cannot take the name of a keyword, a type or `free`, and C's `int` and friends are refused too, so
there is no `@if (1)`. It cannot be redefined, and a name already used above it is refused, since a label would change only its later uses.
Declaring anything with a label's name, whether a function, a variable, a struct or `main`, is a compile error naming the label.

## How it compiles

**Registers.** `r0` returns, `r1` to `r5` are arguments, `r6` to `r11` are temporaries, `r12` holds constants, `r14` is the stack
pointer and `r15` the return address.

`r13` is scratch alongside `r12`. Past five words, arguments go on the stack.

**Stack.** At the bottom of memory, growing down, and **sized from the program, so it can never run out.** The compiler measures every function's frame,
follows every call, and adds up the deepest chain from `main`, which is possible because recursion is refused. Life needs 112 bytes. So a function
needs no check when it moves the stack pointer, and there is no `--stack`. Fahr can bring bounded recursion back, with the same kind of proof as its loops.

**Values.** In a register a value is a whole word, and `Undefined` is `-2^63` for every signed type, so `cadd` and friends spread it. A narrow signed
type then checks the result's range, which also catches `Undefined`. In memory each width reserves its own lowest value, so a load and a store of a narrow
signed value translate, at the cost of a branch. `i64` pays for none of it, apart from division, whose dividend has to be tested as the machine divides
that word like any other.

**Globals.** In memory above the stack, at fixed addresses. Constant initial values only. They and the strings are written by startup code, not the data
section, because that loads at address 0, where the stack is. It is two instructions per four bytes of string, and a data section that could load elsewhere
would remove it. A bigger table of strings is what would make that worthwhile.

**A value bigger than a register** is passed by address, and a returned struct goes through a hidden address. Borrows are
addresses, whose lifetime the compiler checks. An unsized array borrow takes two registers.

**Modules.** The compiler sets `f64` when a program uses a float. `nfas` already does this.

**The first compiler is simple on purpose:** source to `.nfahr`, one pass over the tree, with the range tracking above and
little else. Every local lives in memory and nothing is optimised: Life comes to 4,052 bytes against 1,020 by hand. It is a tool for finding out what is
needed, not the final compiler.

**How it will be proved.** In HOL4, built with CakeML: see [proof/README.md](../proof/README.md). A first slice is proved.

**How it is tested.** `tests/gen.py` compiles and runs programs through `nfas` and `nfrun`. Life has to match the hand-compiled version, and arithmetic,
comparisons and conversions at the edges of every type have to match a Python model written from the reference. `tests/mutation.py` plants bugs in the
generator to show those tests notice.


## Input, output and UI

Everything outside the sandbox is a host call, declared by name and capability. These are plain C-like operations, and they
fit `hostio` as it is: one input, one output, one argument word and one result. A program can use only what its host grants, and a file
lists what it asks for, so a host can refuse it before it runs.

| Area | Calls | Notes |
|---|---|---|
| Text | `print(read u8[] text)`, `scan(edit u8[] into)` | `nfrun`'s capability 1 is `print` today |
| Files | `open(read u8[] path)`, `read(handle, edit u8[] into)`, `write(handle, read u8[] data)`, `close(handle)`, `remove(read u8[] path)` | A handle is a number. The host decides which paths are allowed |
| Sockets | `nopen(read u8[] address)`, `nread(handle, edit u8[] into)`, `nwrite(handle, read u8[] data)`, `nclose(handle)` | A proof of concept. They block, which is of limited use with no threads or async |
| System | `os(edit u8[] into)`, `command(read u8[] line)`, `arg(i64 n, edit u8[] into)`, `env(read u8[] name, edit u8[] into)` | See below |
| Time | `time()`, `sleep(i64 ms)`, `entropy(edit u8[] into)` | The only sources of different results between runs, apart from input |
| Window | `window_open(i64 w, i64 h)`, `window_show(read u8[] rgba)`, `poll_event(edit Event e)` | Built, as capabilities 3, 4 and 5. `window_show` waits for the next frame |
| Audio | `audio_play(read u8[] samples)` | Very rudimentary: one buffer of samples at one fixed format, enough for a beep. Not practical |

```
host i64 open(read u8[] path) = 2;
struct Event { i64 kind; i64 key; i64 x; i64 y; }
```

**`command` ends the sandbox's protection for that program.** It runs anything the operating system will run, so a program holding it can do
whatever the user can. The theorems still hold of the machine, but they stop mattering. It is refused unless the host explicitly allows it, as
every capability is, and a host should show it plainly before allowing it. `nopen` and `open` deserve similar care on a smaller scale.

**A blocking host call is outside fuel.** `nread` can wait forever, and no fuel runs out while it does. That is [a known limit](https://github.com/PUtils/nanoFahr/blob/main/TRUST.md).

**Ordinary library code, not host calls,** covers the rest: string length, comparison and copying, numbers to text and back, `abs`, `min`
and `max`, and memory copying. They run inside the sandbox, so a bug in them cannot escape.

**A small trusted host, in this repository,** carries these out, built on raylib, which is already known from OpenDoctrines. It is
the host that is outside the sandbox, not the program, so this is not "C functions in MicroFahr". `host/mfrun.c` is the runner, and `host/mfwindow.c` the window.

**The rudimentary UI is ordinary MicroFahr code, in a small library:** a framebuffer, filled rectangles, a built-in bitmap font,
and a button as a rectangle plus a mouse test. The host only shows finished frames and passes on input. So a UI looks the same on
every platform, and recorded input replays exactly.

**The fire** fills its framebuffer and calls `window_show`. A frame is 256,000 bytes, and `hostio` copies it a byte at a time.
It runs in a real window, well below 60 frames a second so far: see the measurements when they exist, rather than the budget below. Randomness is a small generator in the program itself, using wrapping `u64` arithmetic, so the same seed gives the same fire on
every machine.

**Rough budget, not measured.** The fire is about 900,000 instructions a frame, which on the C VM nanoFahr had then was about 12 ms, against 16.7 ms
for 60 frames a second, before that copy.

## Building a program

```
mfc life.mfahr -o life       # an executable. With no -o, a.out
./life
mfc life.mfahr -S -o l.nfahr # stop at assembly
mfc life.mfahr --nfb -o l.nfb  # stop at bytecode, for another host
```

`mfc` holds nanoFahr's assembler and a small runner, so it is one file with nothing to find at runtime. An executable is the runner, the bytecode, the bytecode's length, and a
magic number. It starts by reading itself. The program is in the same sandbox as under any host, and the theorems are about the bytecode and the machine, so nothing about them changes.

**The built-in hosts offer capabilities 1, print, 2, reading stdin, 3, `window_open`, 4, `window_show`, and 5, `poll_event`,** and these need no flag: a program that uses 3 to 5 is given the runner with a window, which
links raylib statically and is about 900 KB, and any other is given the 110 KB runner with no graphics library in it. In both the machine is nanoFahr's runner, `hol/vm/nfrun.pnk`, loader and VM proved in HOL4, compiled to Arm64 in the logic where nanoFahr has built that and by `cake` otherwise, and only `host/mfrun.c`, its C side, and the window's small host code are unproved C. A program
using anything else is refused when it is built, not when it runs. Anything more dangerous than these should need the person building it to say so. Unlike `nfrun`, it has no fuel limit, since it is an ordinary program, and not someone else's code being contained.

## Linking

**No linker and no object files.** Every source file is named on one command line and compiled together, into one `.nfahr`:

```
mfc main.mfahr ui.mfahr -o game.nfahr
```

They share one namespace and one set of labels, in the order given, and `global { }` still appears once. Nothing can start in one file and finish in the next. `.ifahr`, imports and separate compilation wait for
Fahr. A library is its source files.

## Division

**A divisor not proved non-zero is a compile error,** as an array index is. There is no way to loosen this in MicroFahr: a config file that could,
giving `Undefined`, waits for Fahr.

## Overflow and narrow types

**Unsigned arithmetic has to be proved not to wrap,** as an index has to be proved in range, or it is a compile error. A value meant to wrap says so in
its type, `modulo u64 seed`, which is Fahr's `modulo` overflow mode arriving early. An expression follows its destination, so `modulo u8 c = a + b;`
wraps even when `a` and `b` are plain `u8`. That reaches through arithmetic only: an index, a call's argument or anything else inside still has to be
proved. See [modulo](reference/modulo.md).

**Narrow signed types leave out their checks where the checker proved them unnecessary:** the range test after an operation, and the translation of
`Undefined` on a load and a store. Measured on the same loop of adds in each type:

| | `i64` | `i32`, `i16`, `i8` | `u64` | `u8` |
|---|---|---|---|---|
| Values loaded from an array, so not proved | 1.00 | 2.4 | 0.98 | 0.97 |
| Values loaded from an array of a range type | 1.00 | 1.06 to 1.14 | | |
| Values proved, in a counted loop | 1.00 | 1.25 | 1.00 | 1.11 |

A value loaded from a plain array is never proved, as the checker cannot know an element is not `Undefined`, so it keeps the full cost. An array whose
elements are a [range type](reference/range.md), `i8 in 0..7 [1024] a`, promises that every element is proved, so loads need no translation and
arithmetic whose ranges fit needs no check. The types exist mostly for compatibility and unusual platforms, and need not match `i64`.

## Open questions

None at the moment. `f64` needs nothing further for now: NaN already does `Undefined`'s job.
