# `as`, and casts

*Operators.*

## Synopsis

```
value as T
(T)value
```

## Description

Converts between number types, the only way to, as nothing converts implicitly. Both spellings mean the same. To an unsigned type it keeps the low bits, so `300 as u8` is 44. To a signed type, a value that does not fit gives `Undefined`. A value that might be `Undefined` going to an unsigned type or `f64` is a compile error, as they cannot hold it.

## Example

```fahr
void f(u8 a) {
    u16 s = a as u16 + (u16)a;
    u8 b = (s / 4) as u8;
    u8 c = (u8)(s / 4);
}
i64 main() {
    return 0;
}
```

## Notes

Both bind tighter than arithmetic. `(T)` is a cast only when a built-in type follows the parenthesis.

## See also

[literals](literals.md)
