# `host/mfrun.c`

The runner inside every program mfc builds: nanoFahr's machine, and a small host. mfc copies this executable and adds the program's bytecode to the end, so the result runs by itself. The program is still inside the sandbox, as it would be under any host, and this host offers it only these capabilities: 1 hostio: write the input bytes to stdout. Returns how many were written. 2 hostio: read up to the output limit from stdin. Returns how many were read. Built with MF_WINDOW, for programs that ask for a window, it also offers the three in mfwindow.h. That build links raylib, so a program that only prints does not carry it. Exit status is the program's own, modulo 256. If it does not halt, a message goes to stderr and the status is 125 for a refused file and 126 for a trap. Status 2 means this file itself could not be read.

## `word_host`

```c
static uint64_t word_host(void *ctx, uint32_t cap, uint64_t a0, uint64_t a1);
```

Answers a word call. Only opening a window is one, so without a window the machine never reaches this.


**Parameters**

- ctx    - unused
- cap    - the capability
- a0, a1 - the arguments


**Return value**

- The answer, or 0.

## `byte_host`

```c
static uint64_t byte_host(void *ctx, uint32_t cap, uint64_t arg, uint8_t *buf, uint64_t in_len, uint64_t out_limit, uint64_t *out_len);
```

Answers a byte call: writing to stdout, reading from stdin, and the window's.


**Parameters**

- ctx       - unused
- cap       - the capability
- arg       - unused
- buf       - the machine's I/O buffer
- in_len    - how many bytes the program sent
- out_limit - how many it can take back
- out_len   - receives how many it is given


**Return value**

- How many bytes moved.

## `status_name`

```c
static const char *status_name(uint32_t s);
```

Words a way of stopping.


**Parameters**

- s - the machine's status


**Return value**

- A description.

## `read_self`

```c
static uint8_t *read_self(const char *argv0, uint64_t *len);
```

Reads this executable into memory, where the program is.


**Parameters**

- argv0 - how it was started, used where the system cannot say where it is
- len   - receives its length


**Return value**

- The bytes, or NULL after saying why.

## `main`

```c
int main(int argc, char **argv);
```

Finds the bytecode at the end of this file, loads it the way nf_file.h describes, and runs it.


**Parameters**

- argc - unused
- argv - only its first, for messages


**Return value**

- The program's exit code, or one of the statuses at the top of this file.
