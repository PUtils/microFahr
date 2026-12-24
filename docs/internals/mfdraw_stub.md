<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>host/mfdraw_stub.c</code></h1>

A placeholder for the draw capability's proved base, so the mfrun_draw variant links before ENOUGH! slice-3 piece 2 ships. * * The real draw base is two proved CakeML programs: fahrdraw's checker (core/fd.pnk, behind fd_init / fd_check in libfahrdraw.a) and * the FahrGPU words→pixels interpreter (nanoFahr/hol/gpu, behind fd_raster, piece 2). Neither can simply be linked here: a CakeML * binary hosts exactly one CakeML runtime, and both libfahrdraw.a and the nanoFahr runner (nfrun's nfrun_cake.S / nfrun_compiled.S) * define cml_main and share one cml_heap / cml_stack. Linking the prebuilt archive beside the runner gives duplicate cml_main and * cake_* symbols. The collision-free shape -- the one the FAHRGPU_RASTER object must take -- is a single Pancake compile that * concatenates nfrun's modules with fahrdraw's fd.pnk and the FahrGPU interpreter (as nfrun_cake.S already concatenates vm/float/ * fast/nfrun), with this file's C providing the FFI both halves call. Until that object exists, these stubs stand in: fd_check * refuses every buffer, so mf_draw draws nothing, and the variant still links and exercises the capability-14 dispatch wiring. * * Build the real base with FAHRGPU_RASTER=<object-or-archive> and this file drops out.

## `fd_init`

```c
int fd_init(uint64_t heap_bytes);
```

The placeholder: it takes no memory and reports success, so mf_draw gets as far as the checker.


**Parameters**

- heap_bytes - how much memory the real library would take (unused here)


**Return value**

- FD_OK always.

## `fd_check`

```c
int fd_check(const uint32_t *words, size_t n, size_t sources, fd_info *info);
```

The placeholder: with no proved checker linked it accepts nothing, so the raster kernel never runs an unchecked buffer.


**Parameters**

- words   - the command words (unused here)
- n       - how many (unused here)
- sources - the sources buffer length (unused here)
- info    - where the buffer's shape would go (unused here)


**Return value**

- FD_E_STATE always: no buffer is accepted.

## `fd_raster`

```c
int fd_raster(const uint32_t *words, size_t n, uint32_t width, uint32_t height, uint32_t *px);
```

The placeholder: it rasterises nothing and reports failure. With the stub fd_check above it is never reached; it exists so mfdraw.c
links.


**Parameters**

- words  - the checked command words (unused here)
- n      - how many (unused here)
- width  - the image width (unused here)
- height - the image height (unused here)
- px     - where the pixels would go (unused here)


**Return value**

- Nonzero always: nothing was written.
