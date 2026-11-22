<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>nread</code></h1>

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
i64 nread(i64 handle, edit u8[] into)
```

## Description

Reads from a socket. It blocks, and no fuel runs out while it waits.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
