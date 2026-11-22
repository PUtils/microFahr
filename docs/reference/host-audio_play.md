<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>audio_play</code></h1>

*Host calls. Status: Designed; no host implements it yet.*

## Synopsis

```
void audio_play(read u8[] samples)
```

## Description

Plays one buffer at one fixed format. Very rudimentary, enough for a beep.

## Notes

Declare it with `host`, naming its capability. A program can use it only if its host grants that capability.

## See also

[host](host.md)
