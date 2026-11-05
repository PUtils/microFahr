# `skip`

*Keywords and statements.*

## Synopsis

```
T name = value skip;
```

## Description

Proves a value by giving [Undefined](undefined.md) to the caller if it is. The analog of Rust's `?`. The enclosing function has to return a signed type or a pointer. A config file will be able to forbid it, as Undefined exists to be handled.

## Example

```fahr
i64 f(i64 a) {
    i64 t = a + 1 skip;
    if (t < 3) {
        return 1;
    }
    return t;
}
i64 main() {
    return 0;
}
```

## See also

[undefined](undefined.md)
