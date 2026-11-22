<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>command</code></h1>

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
i64 command(read u8[] line)
```

## Description

Runs a command on the operating system. **This ends the sandbox's protection for that program,** as it can do whatever the user can. A host should show it plainly before granting it.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
