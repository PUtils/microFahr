<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>scan</code></h1>

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
i64 scan(edit u8[] into)
```

## Description

Reads input into a buffer, giving how many bytes arrived.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
