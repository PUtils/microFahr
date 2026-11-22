<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>nwrite</code></h1>

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
i64 nwrite(i64 handle, read u8[] data)
```

## Description

Writes to a socket.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
