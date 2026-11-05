# `not`, `!`

*Operators.*

## Synopsis

```
not a
!a
```

## Description

Logical not, on `bool`, in two spellings that mean the same.

**Both bind looser than comparison, which differs from C.** `!a == b` means `!(a == b)`, where C reads it as `(!a) == b`. They are the same precedence so that the two spellings can never behave differently. Write `(!a) == b` to get C's meaning.

## Example

```fahr
bool f(u8 a, u8 b) {
    return !a == b;
}
i64 main() {
    return 0;
}
```

## Notes

`!=` is a separate operator, and is not affected.

## See also

[and](and.md), [or](or.md), [operators](operators.md)
