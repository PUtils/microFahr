<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>()</code> call and grouping</h1>

*Operators.*

## Synopsis

```
name(arguments)
(expression)
```

## Description

Calls a function, or groups an expression. Functions can call each other in any order, but **never in a cycle**: a function that could end up calling itself, directly or through others, is a compile error, because the compiler proves the stack fits, and recursion has no bound it can see. A signed result is never proved, since a signature does not say. Any call ends what is proved about globals and pointers.

## Example

```fahr
i64 twice(i64 a) {
    ret a * 2;
}

i64 f() {
    ret (twice(2) + 1) * 3;
}
i64 main() {
    ret 0;
}
```

## See also

[host](host.md), [proof](proof.md)
