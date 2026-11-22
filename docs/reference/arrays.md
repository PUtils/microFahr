<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> Arrays</h1>

*Types.*

## Synopsis

```
T[N] name;
T[N][M] name;
```

## Description

A fixed number of values, held inline, with no pointer involved. `u8[H][W]` is `H` rows of `W` bytes. The length has to be a constant above 0, and labels count. As a `read` or `edit` parameter the length can be left out, as `u8[]`, and the borrow then carries it, which `.len` reads.

A local array has to be given a value before anything can read or write it. `= 0` clears all of it. A global starts cleared.

## Example

```fahr
global {
    u8[4][8] board;
}

void clear() {
    for (i64 y = 0; y < 4; y++) {
        for (i64 x = 0; x < 8; x++) {
            board[y][x] = 0;
        }
    }
}
i64 main() {
    ret 0;
}
```

## Notes

Every index has to be [proved](proof.md) in range. See [index](index-operator.md).

## See also

[index-operator](index-operator.md), [read](read.md), [member](member.md)
