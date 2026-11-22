<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>and</code>, <code>&amp;</code></h1>

*Operators.*

## Synopsis

```
a and b
a & b
```

## Description

Logical and, on `bool`, in two spellings that mean the same. The right side runs only if the left held, and is checked knowing it did, so `i < 8 and a[i] == 0` proves the index.

A `&` before a value, with nothing on its left, takes an [address](ptr.md).

## Example

```fahr
global {
    u8[8] a;
}

bool f(i64 i) {
    if (i is Undefined) {
        ret false;
    }
    ret i >= 0 & i < 8 and a[i] == 0;
}
i64 main() {
    ret 0;
}
```

## Notes

Not bitwise, so `5 & 3` is a compile error. `&&` does not exist. MicroFahr has no bitwise operators, and Fahr adds them.

## See also

[or](or.md), [not](not.md), [operators](operators.md)
