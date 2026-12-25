<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>src/main.c</code></h1>

The MicroFahr compiler's entry point.

## `read_file`

```c
static char *read_file(const char *path);
```

Reads a whole source file into memory.


**Parameters**

- path - the file's path


**Return value**

- Its contents, terminated by a zero byte.


**Errors**

- Exits with status 1 if it cannot be read, or holds a zero byte, which could not be told from the end.

## `asks_only`

```c
static int asks_only(const uint8_t *code, const nf_image *img, const uint8_t *allow);
```

Whether every capability the bytecode requests is one allow names, to pick a runner. The runner's loader, nanoFahr's nfrun.pnk, makes the
same check again and is the one that counts.


**Parameters**

- code  - the bytecode, already accepted by nf_parse
- img   - what nf_parse found in it
- allow - 16 bytes, nonzero for each capability offered


**Return value**

- 1 if they all are, else 0.

## `put_uleb`

```c
static void put_uleb(FILE *out, uint64_t v);
```

Writes a number as WebAssembly writes one: unsigned LEB128, seven bits a byte, low first.


**Parameters**

- out - where
- v   - the number


**Return value**

- None.

## `uleb_len`

```c
static uint64_t uleb_len(uint64_t v);
```

How many bytes put_uleb writes for a number.


**Parameters**

- v - the number


**Return value**

- From 1 to 10.

## `web_name`

```c
static void web_name(const char *path, char *name);
```

The name a web page and its module get: the source file's, without its directory or extension. It is used in a file name, a URL
and the page's text, so it is kept to letters, digits, '-' and '_', or is "program".


**Parameters**

- path - the first source file
- name - receives the name, WEB_NAME_MAX bytes of room


**Return value**

- None.

## `write_page`

```c
static int write_page(const char *path, const unsigned char *page, unsigned long page_len, const char *name, const char *mode);
```

Writes a page with the program's name for @NAME@ and the mode for @MODE@.


**Parameters**

- path           - where
- page, page_len - the page
- name           - the program's name, from web_name
- mode           - the mode's name, from web_modes


**Return value**

- 0 on success, 1 on failure, after saying why.

## `dbg_code_len`

```c
static int64_t dbg_code_len(const char *dbg_path);
```

Reads the `target code_len <n>` the sidecar declares, so the caller can check it against the
assembled bytecode.


**Parameters**

- dbg_path - the .nfdbg sidecar


**Return value**

- The declared instruction count, or -1 if the sidecar cannot be read or has no such line.

## `get64`

```c
static uint64_t get64(const uint8_t *p);
```

The little-endian word at p.


**Parameters**

- p - its first byte


**Return value**

- The word.

## `up8`

```c
static uint64_t up8(uint64_t v);
```

v rounded up to a multiple of 8.


**Parameters**

- v - the number, below 2 ** 63


**Return value**

- The multiple.

## `web_pages`

```c
static uint64_t web_pages(const uint8_t *code, size_t len);
```

The memory the proved runner needs for this bytecode, in pages of 64 KiB, as nfrun.pnk lays it out: 320 bytes, the allow table of 16, the
file, the capability table, the two host buffers, the program's memory and the fast interpreter's table, 16 bytes an instruction.


**Parameters**

- code, len - the bytecode, which the loader accepts


**Return value**

- The number of pages.

## `put_leb_fixed`

```c
static void put_leb_fixed(uint8_t *at, uint64_t v, int width);
```

v in width bytes of LEB128, the last without its top bit: unsigned, or signed if v's top bit in the last byte is 0, as it is for every
size the proved runner takes.


**Parameters**

- at    - where
- v     - the number
- width - how many bytes


**Return value**

- None.

## `write_web`

```c
static int write_web(const char *dir, const char *name, const uint8_t *code, size_t len, int mode);
```

Writes a program for a web page: DIR/index.html, the page with its host, and DIR/NAME.wasm, a runner with the bytecode added as a
custom section named "nanofahr.nfb", which a WebAssembly engine keeps and does not run. For worker and jspi the runner is nanoFahr's
proved one, hol/wasm/runner/nfrun.wasm, with its memory set to what the program needs where nfrun_wasm.h says; for worker,
DIR/coi.js too, the service worker that makes the page cross-origin isolated where its server does not. For c it is nanoFahr's
web/nfweb.c around the tested C VM.


**Parameters**

- dir  - the directory, which exists
- name - the program's name, from web_name
- code - the bytecode
- len  - its length
- mode - WEB_C, WEB_WORKER or WEB_JSPI


**Return value**

- 0 on success, 1 on failure, after saying why.

## `build_program`

```c
static int build_program(const char *asm_path, const char *out_path, int bytecode_only, const char *web, int web_mode, const char *dbg_path);
```

Takes assembly the rest of the way: assembles it, picks the runner that offers what it asks for, and writes the result, which is that runner with the bytecode
added. A program that does not ask for a window does not get the runner that links a graphics library. For a web page, the one web runner offers all five.


**Parameters**

- asm_path      - the assembly
- out_path      - what to write
- bytecode_only - 1 to write the bytecode alone, for another host
- web           - NULL, or the program's name, to write a web page into the directory out_path, with write_web
- web_mode      - for a web page, how it runs: WEB_C, WEB_WORKER or WEB_JSPI
- dbg_path      - NULL, or the .nfdbg sidecar generate_program wrote, whose instruction count is checked against the assembled bytecode


**Return value**

- 0 on success, 1 on failure, after saying why.

## `main`

```c
int main(int argc, char **argv);
```

Runs the compiler. Every file is named together, sharing one namespace and one set of labels in the order given. There is no linker.


**Parameters**

- argc - the argument count
- argv - source files, and: -o FILE to name the output, a.out by default, -S to stop at assembly, --nfb to stop at bytecode, --dump to print the
- syntax tree, --check to only check, --heap BYTES, --proofs FILE to check one source file and write its proofs to FILE for the prover,
- --target web to write a web page instead, into the directory -o names, web by default, and --web c, worker or jspi for how
- it runs: the proved runner in a worker, the default, or through JavaScript Promise Integration, or the tested C VM


**Return value**

- 0 on success, 1 for a compile error, 2 for wrong arguments.


**Example**

- mfc main.mfahr ui.mfahr -o game
- mfc life.mfahr --target web -o out
- mfc fire.mfahr --target web --web jspi
