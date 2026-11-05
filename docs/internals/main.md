# `src/main.c`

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

## `main`

```c
int main(int argc, char **argv);
```

Runs the compiler.


**Parameters**

- argc - the argument count
- argv - --dump file to print the syntax tree, --check file to type check, or file [--stack BYTES] -o out.nfahr to compile


**Return value**

- 0 on success, 1 for a compile error, 2 for wrong arguments.


**Example**

- mfc examples/life.fahr -o life.nfahr
