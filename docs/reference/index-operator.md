<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>[]</code> index</h1>

*Operators.*

## Synopsis

```
array[index]
```

## Description

Reads or writes an element. **An index not proved in range is a compile error,** so there is no hidden check at runtime and no surprise stop. Where an index depends on data, write the test yourself, with [in](in.md) or a comparison.

## Example

```fahr
global {
    u8[8] a;
}

void f(i64 i) {
    if (i is Undefined) {
        ret;
    }
    if (i >= 0 and i < 8) {
        a[i] = 1;
    }
}
i64 main() {
    ret 0;
}
```

## Notes

An array behind a pointer also needs the pointer proved alive.

## See also

[proof](proof.md), [in](in.md), [arrays](arrays.md)
