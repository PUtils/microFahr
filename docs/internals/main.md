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

Runs the compiler. So far it parses and checks a program, as code generation does not exist yet.


**Parameters**

- argc - the argument count
- argv - --dump to print the syntax tree or --check to type check, then the source file


**Return value**

- 0 on success, 1 for a compile error, 2 for wrong arguments.
