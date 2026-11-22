<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>window_open</code></h1>

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
i64 window_open(i64 w, i64 h)
```

## Description

Opens a window showing a frame of `w` by `h` pixels, scaled to fit as it is resized. It gives 0, or -1 if it could not, or one is already open. It is capability 3 in the host `mfc` builds in.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
