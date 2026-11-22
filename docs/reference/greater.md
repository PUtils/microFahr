<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>&gt;</code> greater than</h1>

*Operators.*

## Synopsis

```
a > b
```

## Description

Compares two values of the same type, giving a `bool`. Both sides have to be [proved](proof.md), as comparing with `Undefined` has no answer. Comparisons do not chain, so `a < b < c` is a compile error. In a condition it is what proves a range.

## Example

```fahr
bool f(u8 a) {
    ret a > 3;
}
i64 main() {
    ret 0;
}
```

## See also

[if](if.md)
