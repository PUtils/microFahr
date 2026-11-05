# `remove`

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
i64 remove(read u8[] path)
```

## Description

Deletes a file.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
