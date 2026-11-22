<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>read</code></h1>

*Keywords and statements.*

## Synopsis

```
void f(read T name)
```

## Description

A parameter borrowed for the call and not copied, which the function cannot write. It lasts only for the call. It takes something with a place in memory, or a string for `read u8[]`.

## Example

```fahr
u8 first(read u8[4] a) {
    ret a[0];
}
i64 main() {
    ret 0;
}
```

## See also

[edit](edit.md)
