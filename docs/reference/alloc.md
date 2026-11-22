<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>alloc</code></h1>

*Built in.*

## Synopsis

```
alloc<T>(count)
```

## Description

Asks for room for `count` values of `T`, all zero, and gives a `T[] *` that knows its length. It gives `Undefined` if there is no room, or the count is negative or too large. The count has to be proved. A `T[]` you index through it still needs its index proved, against `.len`.

## Example

```fahr
void f() {
    u8[] * b = alloc<u8>(16) else {
        ret;
    };
    free(b);
}
i64 main() {
    ret 0;
}
```

## Notes

The allocator runs inside the sandbox, as code the compiler adds. Blocks come in powers of two, so asking for 1,000 bytes takes 1,024, and a block is cleared when used again. The heap is 1 MiB unless `mfc --heap BYTES` says otherwise.

## See also

[free](free.md), [ptr](ptr.md)
