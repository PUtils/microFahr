<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>or</code>, <code>|</code></h1>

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
    ret a == 1 or a == 2 | a == 3;
}
i64 main() {
    ret 0;
}
```

## Notes

Not bitwise, and `||` does not exist.

## See also

[and](and.md), [not](not.md), [operators](operators.md)
