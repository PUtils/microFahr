<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>edit</code></h1>

*Keywords and statements.*

## Synopsis

```
void f(edit T name)
```

## Description

A parameter borrowed for the call, which the function can write. Borrowing the same thing twice when one of them can write it is a compile error.

## Example

```fahr
void set(edit u8[4] a) {
    a[0] = 1;
}
i64 main() {
    ret 0;
}
```

## See also

[read](read.md)
