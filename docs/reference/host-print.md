<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>print</code></h1>

*Host calls. Status: Available in `nfrun`.*

## Synopsis

```
void print(read u8[] text)
```

## Description

Writes bytes to standard output.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
