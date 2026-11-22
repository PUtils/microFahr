<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>break</code></h1>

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
    ret 0;
}
```

## See also

[continue](continue.md)
