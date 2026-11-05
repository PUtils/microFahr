# `/` division

*Operators.*

## Synopsis

```
a / b
```

## Description

Division, truncating toward zero. **The divisor has to be proved non-zero,** and otherwise it is a compile error. A config file is planned to allow it, giving `Undefined`. On `f64` none of this applies.

## Example

```fahr
i64 half(i64 a) {
    ret a / 2;
}
i64 main() {
    ret 0;
}
```

## See also

[remainder](remainder.md), [proof](proof.md)
