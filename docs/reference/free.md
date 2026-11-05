# `free`

*Built in. Status: Checked by the compiler; not yet runnable.*

## Synopsis

```
free(pointer);
```

## Description

Gives memory back. The pointer has to be proved alive, and is not proved afterwards, so using it again without a test is a compile error. A label cannot take this name.

## Example

```fahr
void f(ptr<u8[]> p) {
    if (p is Undefined) {
        return;
    }
    free(p);
}
i64 main() {
    return 0;
}
```

## See also

[alloc](alloc.md)
