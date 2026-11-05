# `host`

*Keywords and statements.*

## Synopsis

```
host T name(params) = capability;
```

## Description

Declares a function outside the sandbox, carried out by the host, under a capability number. A file lists what it asks for, so a host can refuse it before it runs. A signed value passed to one has to be [proved](proof.md).

## Example

```fahr
host void print(read u8[] text) = 1;

i64 main() {
    print("hello\n");
    return 0;
}
```

## Notes

Two host functions cannot share a capability number.

## See also

[print](host-print.md)
