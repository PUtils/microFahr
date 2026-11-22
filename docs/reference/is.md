<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>is Undefined</code></h1>

*Keywords and statements.*

## Synopsis

```
value is Undefined
```

## Description

Tests for [Undefined](undefined.md). If it did not hold, the value is proved from there. On a pointer it tests whether it is alive: a freed pointer and a cleared one both count as `Undefined`. So does `else`, and so does `skip`. A type that cannot hold `Undefined` makes this a compile error.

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
