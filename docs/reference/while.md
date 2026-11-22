<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>while</code></h1>

*Keywords and statements.*

## Synopsis

```
while (condition) { }
```

## Description

Repeats a block while a `bool` condition holds.

## Example

```fahr
void f() {
    bool go = true;
    while (go) {
        go = false;
    }
}
i64 main() {
    ret 0;
}
```

## Notes

A signed counter in a `while` is not proved, so a condition on it needs a test first. Prefer [for](for.md) where it fits.

## See also

[for](for.md), [break](break.md)
