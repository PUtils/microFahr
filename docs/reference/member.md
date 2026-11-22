<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>.</code> field and <code>.len</code></h1>

*Operators.*

## Synopsis

```
value.field
array.len
```

## Description

Reads a field of a struct, through a pointer if it is one, or an array's length. `.len` can end a [for](for.md) or an [in](in.md), which proves an index in an unsized borrow.

## Example

```fahr
u8 last(read u8[] s) {
    u8 c = 0;
    for (i64 i = 0; i < s.len; i++) {
        c = s[i];
    }
    ret c;
}
i64 main() {
    ret 0;
}
```

## See also

[struct](struct.md), [arrays](arrays.md)
