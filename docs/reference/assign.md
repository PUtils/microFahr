# `=` assignment

*Operators.*

## Synopsis

```
target = value;
```

## Description

Gives a value to a variable, an element or a field. It is a statement, not an expression. `else` or `skip` can follow it, to handle `Undefined`.

## Example

```fahr
void f() {
    i64 x = 1;
    x = 2;
}
i64 main() {
    return 0;
}
```

## Notes

Assigning to a variable replaces what was proved about it.

## See also

[undefined](undefined.md)
