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

## `build_program`

```c
static int build_program(const char *asm_path, const char *out_path, int bytecode_only);
```

Takes assembly the rest of the way: assembles it, picks the runner that offers what it asks for, and writes the result, which is that runner with the bytecode
added. A program that does not ask for a window does not get the runner that links a graphics library.


**Parameters**

- asm_path      - the assembly
- out_path      - what to write
- bytecode_only - 1 to write the bytecode alone, for another host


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
- syntax tree, --check to only check, --heap BYTES, --proofs FILE to check one source file and write its proofs to FILE for the prover


**Return value**

- 0 on success, 1 for a compile error, 2 for wrong arguments.


**Example**

- mfc main.mfahr ui.mfahr -o game
