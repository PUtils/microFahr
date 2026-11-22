<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> Names</h1>

*Concepts.*

## Description

English letters, digits after the first character, `_` and `-`, and anything else is a compile error. A `-` continues a name only when a letter or `_` comes right after it, so `x-1` is a subtraction, `my-value` is one name, and subtracting `b` from `a` is written `a - b`. One name means one thing at a time, so shadowing is a compile error.

## Example

```fahr-refused
void f() {
    i64 café = 1;
}
i64 main() {
    ret 0;
}
```

This example is refused by the compiler, on purpose.

## Notes

Comments and strings can hold anything.

## See also

[labels](labels.md)
