# `()` call and grouping

*Operators.*

## Synopsis

```
name(arguments)
(expression)
```

## Description

Calls a function, or groups an expression. Functions can call each other in any order. A signed result is never proved, since a signature does not say. Any call ends what is proved about globals and pointers.

## Example

```fahr
i64 twice(i64 a) {
    return a * 2;
}

i64 f() {
    return (twice(2) + 1) * 3;
}
i64 main() {
    return 0;
}
```

## See also

[host](host.md), [proof](proof.md)
