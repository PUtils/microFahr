<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>host/mfdraw.c</code></h1>

The host side of capability 14, the FahrGPU render seam (ENOUGH! slice-3). The guest hands this capability the words of one tick's FahrGPU command buffer; this file checks them with fahrdraw's fd_check, rasterises the checked words to pixels through fd_raster, and writes the frame as a PPM. The words→pixels entry fd_raster is the trusted base's only new C: fahrdraw's checker and raster kernel are proved (fahrdraw/hol), so the glue here never does more than run a proved kernel on a checked buffer. See host/mfdraw.h. The PPM goes to tickNNN.ppm, NNN counting up from 000 across the run, in the directory MFRUN_DRAW_DIR names, or the current directory. Decision 2 of the seam design writes pixels only to the file, never back to the guest, so the capability answers a word count and leaves the I/O buffer's output empty.

## `write_ppm`

```c
static int write_ppm(const char *path, const uint32_t *px, uint32_t width, uint32_t height);
```

Writes width x height premultiplied-RGBA pixels, as fd_rgba packs them, to a binary PPM (P6): the red, green and blue of each pixel,
the alpha dropped. The host runs little-endian, so each pixel's low three bytes are already red, green, blue in order.


**Parameters**

- path   - the file to write
- px     - the pixels, width * height of them
- width  - the image width
- height - the image height


**Return value**

- 0 on success, nonzero if the file could not be written in full.

## `mf_draw`

```c
uint64_t mf_draw(const uint8_t *words, uint64_t len);
```

The capability-14 body. Takes the bytes the program sent -- a whole number of little-endian 32-bit FahrGPU command words -- checks
them with fd_check, rasterises them through fd_raster, and writes the frame to the next tickNNN.ppm. A buffer fd_check rejects, or a
frame that cannot be rasterised or written, draws nothing. The words are copied to an aligned buffer before the cast to uint32_t.


**Parameters**

- words - the command words as bytes, from the I/O buffer
- len   - their length in bytes


**Return value**

- The number of words drawn, or 0 when the buffer was rejected or the frame could not be produced.
