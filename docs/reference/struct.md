<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>struct</code></h1>

*Types.*

## Synopsis

```
struct Name {
    T field;
}
```

## Description

Declares a group of named fields, held inline. A struct has to be declared before it is used as a type, and cannot hold itself by value, though it can hold a `ptr` to itself.

A local struct has to be given a value before use, and `= 0` clears all of it.

## Example

```fahr
struct Point {
    i64 x;
    i64 y;
}

void f(edit Point p) {
    p.x = 1;
}
i64 main() {
    ret 0;
}
```

## Notes

Signed fields are never proved, as anything could have written them.

## See also

[member](member.md), [ptr](ptr.md)
