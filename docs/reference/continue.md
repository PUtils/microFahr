<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>continue</code></h1>

*Keywords and statements.*

## Synopsis

```
continue;
```

## Description

Goes to the next round of the innermost loop. Outside a loop it is a compile error.

## Example

```fahr
void f() {
    for (i64 i = 0; i < 4; i++) {
        continue;
    }
}
i64 main() {
    ret 0;
}
```

## See also

[break](break.md)
