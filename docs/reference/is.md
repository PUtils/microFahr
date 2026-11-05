# `is Undefined`

*Keywords and statements.*

## Synopsis

```
value is Undefined
```

## Description

Tests for [Undefined](undefined.md). If it did not hold, the value is proved from there. On a pointer it compares the generation number, and so tests whether the pointer is alive. A type that cannot hold `Undefined` makes this a compile error.

## Example

```fahr
i64 f(i64 a) {
    if (a is Undefined) {
        ret 0;
    }
    ret 1;
}
i64 main() {
    ret 0;
}
```

## See also

[undefined](undefined.md), [proof](proof.md)
