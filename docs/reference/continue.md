# `continue`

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
    return 0;
}
```

## See also

[break](break.md)
