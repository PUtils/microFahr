<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>in</code>, <code>..</code></h1>

*Keywords and statements.*

## Synopsis

```
value in from..to
```

## Description

Tests that a value is at least `from` and below `to`, the same as `value >= from and value < to`. It proves the range inside the branch, and can use `.len` as its end.

## Example

```fahr
global {
    u8[8] a;
}

void f(i64 i) {
    if (i is Undefined) {
        ret;
    }
    if (i in 0..8) {
        a[i] = 1;
    }
}
i64 main() {
    ret 0;
}
```

## See also

[index-operator](index-operator.md), [proof](proof.md), [range types](range.md), which use the same `from..to`
