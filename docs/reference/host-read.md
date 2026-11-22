<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>read</code></h1>

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
i64 read(i64 handle, edit u8[] into)
```

## Description

Reads from a file, giving how many bytes arrived.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
