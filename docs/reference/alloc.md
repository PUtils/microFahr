# `alloc`

*Built in. Status: Checked by the compiler; not yet runnable.*

## Synopsis

```
alloc<T>(count)
```

## Description

Asks for room for `count` values of `T`, and gives a `ptr<T[]>` that knows its length, or `Undefined` if it fails. The count has to be proved.

## Example

```fahr
void f() {
    ptr<u8[]> b = alloc<u8>(16) else {
        return;
    };
    free(b);
}
i64 main() {
    return 0;
}
```

## Notes

The allocator runs inside the sandbox, as ordinary code. It is not built yet, so a program using this checks but cannot run.

## See also

[free](free.md), [ptr](ptr.md)
