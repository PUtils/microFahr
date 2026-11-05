# `gc`, `ngc` (reserved)

*Keywords and statements.*

## Description

Reserved for Fahr, which chooses memory management per function. MicroFahr only has manual allocation, so writing either is a compile error.

## Example

```fahr-refused
ngc void f() {
}
i64 main() {
    return 0;
}
```

This example is refused by the compiler, on purpose.

## Notes

Status: reserved.
