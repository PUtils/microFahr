<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> Range types, <code>T in from..to</code></h1>

*Types.*

## Synopsis

```
i64 in 0..100 name
i8 in -100..101 [64] name
i64 in 1..1000 f(i64 in 0..10 x)
```

## Description

A range type holds only the numbers from `from` up to, but not including, `to`, as [in](in.md) tests them. So `i64 in 0..100` is 0 to 99.
**It is never [Undefined](undefined.md),** so a value read from one is proved, with its range, and needs no test before it is used.

That is what carries a proof to where the checker cannot follow it by itself:

- **Across a call.** A parameter's range is proved at every call and holds inside the function, and a result's range is proved at every `ret` and
  holds wherever the function is called.
- **Into memory.** An array's elements, a struct's fields and globals keep their range between reads, so a loaded value is proved. Narrow types
  then leave out their checks, as described in [the design](../design.md#overflow-and-narrow-types).

**Every write has to be proved inside the range,** or it is a compile error: a declaration, an assignment, an argument, a `ret`, and `++` and
`--`. Arithmetic does not stay in a range by itself, so `x + 1` has `x`'s type without the range, and storing it back needs its own proof.

The ends are constants: numbers, negative numbers, [labels](labels.md), or an expression in parentheses. A range has to fit inside its type,
cannot be empty, and cannot be [modulo](modulo.md), since a value that wraps has no range to keep.

Memory that starts cleared holds 0, so **a range has to include 0** for an array's elements, a struct's fields, what [alloc](alloc.md) gives, and a
global with no initial value.

Through a borrow, ranges have to match exactly for [edit](edit.md), as the function writes what the owner keeps. A [read](read.md) borrow can be wider
than what it borrows, or have no range at all. A pointer's target has to match exactly too. [host](host.md) functions cannot use range types, since
the host writes memory outside what is proved.

## Example

```fahr
global {
    i8 in -100..101 [64] samples;
    u8[10] table;
}
i64 in 0..10 bucket(i64 v) {
    if (v is Undefined) {
        ret 0;
    }
    if (v in 0..10) {
        ret v;
    }
    ret 9;
}
u8 at(i64 in 0..10 i) {
    ret table[i];
}
i64 main() {
    i64 in 0..10 k = bucket(42);
    table[k] = 7;
    samples[0] = -5;
    i8 s = samples[0];
    i8 t = s * 2;
    ret at(k) as i64;
}
```

`table[i]` needs no test, as `i` is proved in `0..10` by its type. `s * 2` is proved to fit, as `s` comes from an array whose elements are
from -100 to 100.

```fahr-refused
i64 f(i64 in 0..10 x) {
    ret x;
}
i64 main() {
    i64 a = 50;
    ret f(a);
}
```

This example is refused by the compiler, on purpose: `a` is 50, outside `0..10`.

## See also

[in](in.md), [proof](proof.md), [undefined](undefined.md), [arrays](arrays.md), [call](call.md)
