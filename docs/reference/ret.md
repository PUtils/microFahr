<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>ret</code></h1>

*Keywords and statements.*

## Synopsis

```
ret value;
ret;
```

## Description

Leaves a function. A function that returns a value has to return one on every path, and reaching its end without one is a compile error. Returning `Undefined` is allowed for signed types and pointers.

## Example

```fahr
i64 f(i64 a) {
    ret a + 1;
}
i64 main() {
    ret 0;
}
```

## See also

[void](void.md)
