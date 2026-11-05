# `window_open`

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
i64 window_open(i64 w, i64 h)
```

## Description

Opens a window.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
