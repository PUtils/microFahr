# `or`, `|`

*Operators.*

## Synopsis

```
a or b
a | b
```

## Description

Logical or, on `bool`, in two spellings that mean the same. The right side runs only if the left did not hold.

## Example

```fahr
bool f(u8 a) {
    return a == 1 or a == 2 | a == 3;
}
i64 main() {
    return 0;
}
```

## Notes

Not bitwise, and `||` does not exist.

## See also

[and](and.md), [not](not.md), [operators](operators.md)
