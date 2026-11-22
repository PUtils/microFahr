<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>open</code></h1>

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
i64 open(read u8[] path)
```

## Description

Opens a file, giving a handle. The host decides which paths are allowed.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
