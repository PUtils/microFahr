<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> Pointers: <code>*</code>, <code>&amp;</code>, <code>ptr</code>, <code>adr</code></h1>

*Types.*

## Synopsis

```
T *name         T ptr name        a pointer to one value
T[] *name       T[] ptr name      a pointer to an array that knows its length
*p              ptr p             what p points at
&x              adr x             the address of x
```

## Description

Pointers are spelled as in C, with `*` and `&`, and `ptr` and `adr` mean exactly the same in the same places. `p.x` follows a pointer by itself, so there is no `->`.

There is no null, as a pointer that failed or died is [Undefined](undefined.md). There is no pointer arithmetic, and no casting to or from integers.

**`&` takes the address of a global, or a part of one.** A local's address could outlive it, and nothing could catch that, so it is a compile error, and locals use [read](read.md) and [edit](edit.md). A pointer to a global is always alive.

## Example

```fahr
struct Point {
    i64 x;
}

void f(Point * p) {
    if (p is Undefined) {
        ret;
    }
    p.x = 1;
}
i64 main() {
    ret 0;
}
```

## Notes

A pointer has to be proved alive before use, with `is Undefined`, which compares a generation number. Any call ends that proof, as the call could have freed it.

## See also

[alloc](alloc.md), [free](free.md), [is](is.md)
