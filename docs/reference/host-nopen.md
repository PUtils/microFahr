<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>nopen</code></h1>

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
i64 nopen(read u8[] address)
```

## Description

Opens a socket, giving a handle. A proof of concept, of limited use with no threads or async.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
