<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>poll_event</code></h1>

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
i64 poll_event(edit Event e)
```

## Description

Takes the next input event, into `struct Event { i64 kind; i64 key; i64 x; i64 y; }`, giving 1 if there was one, 0 if not, and -1 with no window open. A `kind` of 1 is the window being closed, 2 a key, in `key`, and 3 a mouse click, at `x` and `y` in the frame's pixels. It is capability 5 in the host `mfc` builds in.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
