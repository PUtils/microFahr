<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>if</code>, <code>else</code></h1>

*Keywords and statements.*

## Synopsis

```
if (condition) { } else if (condition) { } else { }
```

## Description

Runs a block when a `bool` condition holds. The parentheses and braces are required. What the condition says is [proved](proof.md) inside the branch. If a branch always leaves, what must hold to get past it is proved from there on.

## Example

```fahr
i64 sign(i64 x) {
    if (x is Undefined) {
        ret 0;
    }
    if (x < 0) {
        ret -1;
    } else if (x > 0) {
        ret 1;
    }
    ret 0;
}
i64 main() {
    ret 0;
}
```

## Notes

`else` also follows a value, to handle `Undefined`. See [Undefined](undefined.md).

## See also

[bool](bool.md), [proof](proof.md)
