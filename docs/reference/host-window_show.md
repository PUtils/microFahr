<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>window_show</code></h1>

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
void window_show(read u8[] rgba)
```

## Description

Shows a finished frame, four bytes a pixel in red, green, blue, alpha order, from the top, and waits for the next one, so a program needs no clock. A frame of the wrong size, or with no window open, is ignored. It is capability 4 in the host `mfc` builds in.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
