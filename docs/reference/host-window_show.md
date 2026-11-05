# `window_show`

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
void window_show(read u8[] rgba)
```

## Description

Shows a finished frame, and waits for the next one, so a program needs no clock.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
