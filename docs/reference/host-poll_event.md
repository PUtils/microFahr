# `poll_event`

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
i64 poll_event(edit Event e)
```

## Description

Takes the next input event.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
