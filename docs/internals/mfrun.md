<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>host/mfrun.c</code></h1>

The runner inside every program mfc builds: nanoFahr's runner, hol/vm/nfrun.pnk, with this file as its C side in place of nanoFahr's hol/vm/rt/nfrt.c. mfc copies this executable and adds the program's bytecode to the end, so the result runs by itself. nfrun.pnk loads the bytecode, as nanoFahr's fileScript.sml defines loading, and runs it on the VM proved in HOL4. This file reads the bytecode out of the executable, answers the foreign calls nfrun.pnk makes, and exits. It moves bytes and decides nothing about the file. The program is still inside the sandbox, as it would be under any host, and this host offers it only these capabilities: 1 hostio: write the input bytes to stdout. Returns how many were written. 2 hostio: read up to the output limit from stdin. Returns how many were read. Built with MF_WINDOW, for programs that ask for a window, it also offers the three in mfwindow.h. That build links raylib, so a program that only prints does not carry it. Exit status is the program's own, modulo 256. If it does not halt, a message goes to stderr and the status is 125 for a refused file and 126 for a trap. Status 2 means this file itself could not be read, or the program does not fit in memory.

## `put64`

```c
static void put64(unsigned char *p, uint64_t v);
```

Writes a word as 8 little-endian bytes.


**Parameters**

- p - where
- v - the word


**Return value**

- None.

## `get64`

```c
static uint64_t get64(const unsigned char *p);
```

Reads a word from 8 little-endian bytes.


**Parameters**

- p - where


**Return value**

- The word.

## `stop`

```c
static void stop(int status);
```

Closes the window, if there is one, and exits.


**Parameters**

- status - the exit status


**Return value**

- Does not return.

## `ffiargs`

```c
void ffiargs(unsigned char *c, long clen, unsigned char *a, long alen);
```

nfrun.pnk's @args: the fuel, the loader's limits, and the lengths of the file and the allow table, one word each. An ordinary program
runs until it stops, so the fuel is all there is. A host running someone else's code would set a limit.


**Parameters**

- c, clen - unused
- a       - the 64 bytes to fill
- alen    - their length


**Return value**

- None.

## `ffiallow`

```c
void ffiallow(unsigned char *c, long clen, unsigned char *a, long alen);
```

nfrun.pnk's @allow: one byte per capability, nonzero when this host offers it.


**Parameters**

- c, clen - unused
- a       - the table to fill
- alen    - its length


**Return value**

- None.

## `ffifile`

```c
void ffifile(unsigned char *c, long clen, unsigned char *a, long alen);
```

nfrun.pnk's @file: the bytecode.


**Parameters**

- c, clen - unused
- a       - where it goes
- alen    - its length


**Return value**

- None.

## `parse_error`

```c
static const char *parse_error(uint64_t r);
```

Words a reason the loader refused the bytecode, numbered as in nanoFahr's tools/nf_file.h.


**Parameters**

- r - the reason


**Return value**

- A description.

## `status_name`

```c
static const char *status_name(uint64_t s);
```

Words a way of stopping.


**Parameters**

- s - the machine's status


**Return value**

- A description.

## `ffidone`

```c
void ffidone(unsigned char *c, long clen, unsigned char *a, long alen);
```

nfrun.pnk's @done, its last call: how the program ended, or why it never ran. Exits with the status at the top of this file.


**Parameters**

- c     - four words: 0, the status, the halt value and the pc after a run; 1 and the reason for a refusal; 2 when it does not fit
- clen  - their length
- a     - unused
- alen  - unused


**Return value**

- Does not return.

## `ffihost`

```c
void ffihost(unsigned char *c, long clen, unsigned char *a, long alen);
```

nfrun.pnk's @host, a word call. Only opening a window is one, so without a window the machine never reaches this with a granted capability.


**Parameters**

- c    - three words: the capability and the two arguments
- clen - their length
- a    - the word answered
- alen - its length


**Return value**

- None.

## `ffihostio`

```c
void ffihostio(unsigned char *c, long clen, unsigned char *a, long alen);
```

nfrun.pnk's @hostio, a byte call: writing to stdout, reading from stdin, and the window's.


**Parameters**

- c    - the capability, the argument and the output limit, one word each, then the bytes the program sent
- clen - their length
- a    - the answer, then how many bytes come back, then those bytes
- alen - its length, 16 more than the output limit


**Return value**

- None.

## `cml_exit`

```c
void cml_exit(int arg);
```

Where CakeML's runtime stops: only for lack of stack or heap, since nfrun.pnk ends through @done.


**Parameters**

- arg - CakeML's code, 0 for an ordinary end


**Return value**

- Does not return.

## `cml_err`

```c
void cml_err(int arg);
```

The same as cml_exit.


**Parameters**

- arg - CakeML's code


**Return value**

- Does not return.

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

## `heap_bytes`

```c
static uint64_t heap_bytes(void);
```

How much heap nfrun.pnk gets: room for the allow table, the bytecode, the fast interpreter's table, the capability table, the I/O buffers and the program's memory,
as the header asks, and some to spare. The header is only read to size the heap. nfrun.pnk checks it, and asks for no more than it is given.


**Parameters**

- None.


**Return value**

- The size in bytes, a whole number of MiB.

## `main`

```c
int main(int argc, char **argv);
```

Finds the bytecode at the end of this file and hands it to nfrun.pnk, which loads and runs it and ends the process through ffidone.


**Parameters**

- argc - unused
- argv - only its first, for messages


**Return value**

- One of the statuses at the top of this file, when the bytecode cannot be found or the heap cannot be had.
