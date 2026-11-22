<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>++</code>, <code>--</code></h1>

*Operators.*

## Synopsis

```
i++;
++i;
i--;
--i;
```

## Description

Adds or subtracts one. Both positions mean the same, because **these are whole statements, and cannot be part of an expression,** so `a[i++] = i++` is never a question. On a signed variable the result is not proved, unless the compiler knows the range, as in a recognised [for](for.md).

## Example

```fahr
void f() {
    i64 live = 0;
    live++;
    for (i64 i = 0; i < 4; i++) {
    }
}
i64 main() {
    ret 0;
}
```

## See also

[for](for.md)
