<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>host/mfwindow.c</code></h1>

A window, for programs that ask for one, built on raylib. This is host code, outside the sandbox and outside the proofs, and it is kept small for that reason. The program only hands over finished frames and is told about input. Everything these functions read comes from the program, so nothing here trusts a size.

## `mf_window_open`

```c
uint64_t mf_window_open(uint64_t w, uint64_t h);
```

Opens the window, with a frame of the size asked for, shown as large as fits at a whole-number scale. A window can be resized afterwards.


**Parameters**

- w - the frame's width in pixels
- h - the frame's height in pixels


**Return value**

- 0, or the word for -1 if the size is unreasonable, one is already open, or the system would not open it.

## `mf_window_show`

```c
uint64_t mf_window_show(const uint8_t *rgba, uint64_t len);
```

Shows a finished frame, scaled to the window, and waits for the next frame, so a program needs no clock.


**Parameters**

- rgba - the pixels, four bytes each, row by row from the top
- len  - how many bytes


**Return value**

- 0, or the word for -1 if no window is open, or the frame is not the size the window was opened with.

## `put_word`

```c
static void put_word(uint8_t *out, int index, int64_t value);
```

Writes one field of an Event, as MicroFahr lays out an i64.


**Parameters**

- out   - the event's bytes
- index - which field
- value - its value


**Return value**

- None.

## `mf_poll_event`

```c
uint64_t mf_poll_event(uint8_t *out, uint64_t limit, uint64_t *out_len);
```

Takes the next input event, written as struct Event { i64 kind; i64 key; i64 x; i64 y; }. Closing the window gives a quit, once and then not again.


**Parameters**

- out     - where to write it
- limit   - how many bytes there is room for
- out_len - receives how many were written


**Return value**

- 1 if there was an event, 0 if not, or the word for -1 if no window is open or there is no room for an Event.

## `mf_window_close`

```c
void mf_window_close(void);
```

Closes the window, if one is open.


**Parameters**

- None.


**Return value**

- None.
