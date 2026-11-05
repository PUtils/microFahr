# `^`, `<<`, `>>` (not in MicroFahr)

*Operators.*

## Description

MicroFahr has no bitwise operators, and these are compile errors. Fahr adds them. Multiply and divide cover shifts where needed.

## Example

```fahr-refused
u64 f(u64 a) {
    return a << 1;
}
i64 main() {
    return 0;
}
```

This example is refused by the compiler, on purpose.

## Notes

Status: reserved.
