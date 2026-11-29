<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>host/mfrecord.c</code></h1>

The window capabilities of mfwindow.h with no window, for the tests: each frame is checked as mfwindow.c checks it, and its hash is written to stderr, "frame N HASH", N from 0 and HASH the 32-bit FNV-1a of its bytes in hex. After MF_FRAMES frames, 60 by default, the next poll_event is a quit. tests/web.py compares these hashes with a web page's. Built only for the tests, never into mfc.

## `mf_window_open`

```c
uint64_t mf_window_open(uint64_t w, uint64_t h);
```

Takes the frame's size, refusing what mfwindow.c refuses.


**Parameters**

- w - the frame's width in pixels
- h - the frame's height in pixels


**Return value**

- 0, or the word for -1 if the size is unreasonable or one is already open.

## `mf_window_show`

```c
uint64_t mf_window_show(const uint8_t *rgba, uint64_t len);
```

Writes the frame's hash.


**Parameters**

- rgba - the pixels, four bytes each, row by row from the top
- len  - how many bytes


**Return value**

- 0, or the word for -1 if no window is open, or the frame is not the size the window was opened with.

## `mf_poll_event`

```c
uint64_t mf_poll_event(uint8_t *out, uint64_t limit, uint64_t *out_len);
```

No event until MF_FRAMES frames have been shown, then a quit, once.


**Parameters**

- out     - where to write the event
- limit   - how many bytes there is room for
- out_len - receives how many were written


**Return value**

- 1 for the quit, 0 for none, or the word for -1 if no window is open or there is no room for an Event.

## `mf_window_close`

```c
void mf_window_close(void);
```

Nothing to close.


**Parameters**

- None.


**Return value**

- None.
