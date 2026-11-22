<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>free</code></h1>

*Built in.*

## Synopsis

```
free(pointer);
```

## Description

Gives memory back. It takes what [alloc](alloc.md) gave, a `T[] *`, proved alive, and every pointer in scope stops being proved afterwards, so using one again without a test is a compile error. Every copy is dead from then on: testing it gives `Undefined`, even once the memory is in use again. A label cannot take this name.

A function that could free something, directly or through what it calls, cannot be given a borrow of what a pointer points at, so memory is never freed while something borrows it. Working out an index, a value or another argument cannot free it either, while the same statement is using the pointer. Each of those is a compile error, and the way out is to do the freeing first, or to pass the pointer and test it inside.

## Example

```fahr
void f(u8[] * p) {
    if (p is Undefined) {
        ret;
    }
    free(p);
}
i64 main() {
    ret 0;
}
```

## See also

[alloc](alloc.md)
