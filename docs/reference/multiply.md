<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>*</code> multiplication</h1>

*Operators.*

## Synopsis

```
a * b
```

## Description

Multiplication of two values of the same type. A literal takes the other side's type. On a signed type a result that does not fit gives [Undefined](undefined.md), and it is [proved](proof.md) only if the ranges show it fits. On an unsigned type it has to be proved not to wrap, or be [modulo](modulo.md). 

## Example

```fahr
i64 f(i64 a) {
    ret a * 2;
}
i64 main() {
    ret 0;
}
```

## See also

[proof](proof.md)

## Notes

A `*` before a value, with nothing to multiply, follows a [pointer](ptr.md).
