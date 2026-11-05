# `bool`

*Types.*

## Synopsis

```
bool name = true;
```

## Description

`true` or `false`. Conditions have to be this type, so `if (n)` on a number is a compile error. It has only `==` and `!=`, plus [and](and.md), [or](or.md) and [not](not.md).

## Example

```fahr
void f(u8 n) {
    bool big = n > 3;
    if (big) {
    }
}
i64 main() {
    return 0;
}
```

## See also

[if](if.md), [and](and.md)
