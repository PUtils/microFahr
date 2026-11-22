<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>modulo</code></h1>

*Keyword.*

## Synopsis

```
modulo u8 name
modulo u64[16] name
```

## Description

Marks an unsigned type whose arithmetic wraps, so `255 + 1` is `0` in a `modulo u8`. **Without it, unsigned arithmetic has to be proved not to wrap,**
as an index has to be proved in range, or it is a compile error. Wrapping is usually a bug, so the program says where it is meant.

A `modulo` type and the same type without it are interchangeable. Arithmetic wraps if either side is `modulo`, or if its result goes straight to something `modulo`, as an expression follows its destination: `modulo u8 c = a + b;` wraps even when `a` and `b` are plain `u8`. That reaches through arithmetic only, so an index, a call's argument or anything else inside the expression still has to be proved. Only unsigned types can be
`modulo` in MicroFahr. Signed types give [Undefined](undefined.md) instead. Fahr will have more overflow modes, and `modulo` is the first.

`as` to an unsigned type still keeps the low bits, as it is already a request to cut a number down.

## Example

```fahr
global {
    modulo u64 seed = 5;
}
u64 next() {
    seed = seed * 6364136223846793005 + 1442695040888963407;
    ret seed / 4294967296;
}
i64 main() {
    u64 r = next();
    ret 0;
}
```

```fahr-refused
u8 add(u8 a, u8 b) {
    ret a + b;
}
i64 main() {
    ret 0;
}
```

This example is refused by the compiler, on purpose: `a + b` can be more than 255. Testing the inputs first, or making the result `u16`, proves it.

## See also

[u8](u8.md), [u64](u64.md), [as](as.md), [undefined](undefined.md)
