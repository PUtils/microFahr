<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>host</code></h1>

*Keywords and statements.*

## Synopsis

```
host T name(params) = capability;
```

## Description

Declares a function outside the sandbox, carried out by the host, under a capability number. A file lists what it asks for, so a host can refuse it before it runs. A signed value passed to one has to be [proved](proof.md).

An executable built by `mfc` has a small host inside it, offering capability 1, print, 2, reading stdin, 3, [window_open](host-window_open.md), 4, [window_show](host-window_show.md), and 5, [poll_event](host-poll_event.md). A program asking for any other is refused when it is built. `mfc --nfb` builds for a different host.

## Example

```fahr
host void print(read u8[] text) = 1;

i64 main() {
    print("hello\n");
    ret 0;
}
```

## Notes

Two host functions cannot share a capability number.

## See also

[print](host-print.md)
