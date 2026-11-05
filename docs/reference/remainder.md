# `%` remainder

*Operators.*

## Synopsis

```
a % b
```

## Description

The remainder after division, with the sign of `a`. The divisor has to be proved non-zero. Not on `f64`.

## Example

```fahr
u64 f(u64 a) {
    ret a % 10;
}
i64 main() {
    ret 0;
}
```

## See also

[divide](divide.md)
