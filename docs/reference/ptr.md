# `ptr`

*Types.*

## Synopsis

```
ptr<T> name
ptr<T[]> name
```

## Description

A pointer to one value, or to an array that knows its length. It takes this spelling on purpose, so nobody writes one by accident. There is no null, as a pointer that failed or died is [Undefined](undefined.md). There is no pointer arithmetic, and no casting to or from integers.

## Example

```fahr
struct Point {
    i64 x;
}

void f(ptr<Point> p) {
    if (p is Undefined) {
        return;
    }
    p.x = 1;
}
i64 main() {
    return 0;
}
```

## Notes

A pointer has to be proved alive before use, with `is Undefined`, which compares a generation number. Any call ends that proof, as the call could have freed it.

## See also

[alloc](alloc.md), [free](free.md), [is](is.md)
