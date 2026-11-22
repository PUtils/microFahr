<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>os</code></h1>

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
i64 os(edit u8[] into)
```

## Description

Writes the operating system's name.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
