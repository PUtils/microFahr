# `arg`

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
i64 arg(i64 n, edit u8[] into)
```

## Description

Writes a command-line argument.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
