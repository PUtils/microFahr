<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> Proof</h1>

*Concepts.*

## Description

The compiler tracks what is proved through the code. Where it cannot follow, across a call or through memory, a [range type](range.md) carries the proof in the type. **A value has to be proved not to be Undefined** before use in a condition, an index, a host call's argument or a divisor.

**Proved:** a literal, a value after a test, a counter in a recognised [for](for.md), an unsigned value, anything read from a [range type](range.md), and arithmetic on proved values when their ranges show it cannot overflow.

**Not proved:** a function's parameters and results, and signed array elements and struct fields, as any of them could hold `Undefined`, unless their type is a [range type](range.md).

**A proof ends** when the variable is assigned, after a branch or loop that writes it, and for globals and pointers after any call. A call inside a condition counts too: in `if (g < 4 and f())`, `f` could change the global `g`, so inside the branch nothing is known about it. Every function starts knowing nothing about globals.

The compiler can be too cautious: a correct program may not compile until a test is written out. That is the intended trade.

## Example

```fahr-refused
global {
    u8[8] a;
}

void f(i64 i) {
    a[i] = 1;
}
i64 main() {
    ret 0;
}
```

This example is refused by the compiler, on purpose.

## See also

[undefined](undefined.md), [index-operator](index-operator.md), [divide](divide.md)
