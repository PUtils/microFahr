# `break`

*Keywords and statements.*

## Synopsis

```
break;
```

## Description

Leaves the innermost loop. Outside a loop it is a compile error.

## Example

```fahr
void f() {
    for (;;) {
        break;
    }
}
i64 main() {
    return 0;
}
```

## See also

[continue](continue.md)
