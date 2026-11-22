<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>for</code></h1>

*Keywords and statements.*

## Synopsis

```
for (first; condition; update) { }
```

## Description

A C-style loop. Any part but the body can be left out. **The compiler recognises one shape:** a counter declared in the first part, compared with its limit in the condition, stepped by one, and not changed in the body. That counter is then proved and has a known range, so indexes built from it need no check.

## Example

```fahr
global {
    u8[8] a;
}

void f() {
    for (i64 i = 0; i < 8; i++) {
        a[i] = 1;
    }
    for (i64 i = 7; i >= 1; i--) {
        a[i] = a[i - 1];
    }
}
i64 main() {
    ret 0;
}
```

## Notes

Any other `for` works, but proves nothing about what it writes.

A limit that cannot stop the counter before it wraps, like `for (u8 i = 7; i >= 0; i--)`, is not the recognised shape, as `i` would run past it.

## See also

[increment](increment.md), [proof](proof.md)
