# `return`

*Keywords and statements.*

## Synopsis

```
return value;
return;
```

## Description

Leaves a function. A function that returns a value has to return one on every path, and reaching its end without one is a compile error. Returning `Undefined` is allowed for signed types and pointers.

## Example

```fahr
i64 f(i64 a) {
    return a + 1;
}
i64 main() {
    return 0;
}
```

## See also

[void](void.md)
