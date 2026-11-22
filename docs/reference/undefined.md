<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>Undefined</code></h1>

*Keywords and statements.*

## Synopsis

```
Undefined
```

## Description

A value meaning something went wrong, not undefined behaviour. It is one reserved pattern, the lowest of each signed type, the way NaN is for floats, so it costs no runtime tag. A signed operation gives it when the result does not fit, or an input already was it, so it spreads. Pointers use it for a failed allocation or a dead pointer. Unsigned types, `f64` and `bool` do not have it.

There are three ways to handle it: [is Undefined](is.md), `else`, and [skip](skip.md). `else` takes a block, which has to leave:

## Example

```fahr
i64 f(i64 a) {
    i64 t = a + 1 else {
        ret 0;
    };
    ret t;
}
i64 main() {
    ret 0;
}
```

## Notes

It holds one fact and no reason.

## See also

[proof](proof.md), [is](is.md), [skip](skip.md)
