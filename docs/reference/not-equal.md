# `!=` not equal to

*Operators.*

## Synopsis

```
a != b
```

## Description

Compares two values of the same type, giving a `bool`. Both sides have to be [proved](proof.md), as comparing with `Undefined` has no answer. Comparisons do not chain, so `a < b < c` is a compile error. In a condition it is what proves a range.

## Example

```fahr
bool f(u8 a) {
    return a != 3;
}
i64 main() {
    return 0;
}
```

## See also

[if](if.md)
