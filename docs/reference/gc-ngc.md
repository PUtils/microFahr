<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>gc</code>, <code>ngc</code> (reserved)</h1>

*Keywords and statements.*

## Description

Reserved for Fahr, which chooses memory management per function. MicroFahr only has manual allocation, so writing either is a compile error.

## Example

```fahr-refused
ngc void f() {
}
i64 main() {
    ret 0;
}
```

This example is refused by the compiler, on purpose.

## Notes

Status: reserved.
