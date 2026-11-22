<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>entropy</code></h1>

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
i64 entropy(edit u8[] into)
```

## Description

Writes random bytes from the host. Results using it differ between runs.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
