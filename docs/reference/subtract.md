# `-` subtraction

*Operators.*

## Synopsis

```
a - b
```

## Description

Subtraction of two values of the same type. A literal takes the other side's type. On a signed type a result that does not fit gives [Undefined](undefined.md), and it is [proved](proof.md) only if the ranges show it fits. On an unsigned type it wraps. A `-` needs spaces between names, as `a-b` is one name. See [names](names.md).

## Example

```fahr
i64 f(i64 a) {
    return a - 2;
}
i64 main() {
    return 0;
}
```

## See also

[proof](proof.md)
