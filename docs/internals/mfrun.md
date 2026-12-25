<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>host/mfrun.c</code></h1>

The runner inside every program mfc builds: nanoFahr's runner, hol/vm/nfrun.pnk, with this file as its C side in place of nanoFahr's hol/vm/rt/nfrt.c. mfc copies this executable and adds the program's bytecode to the end, so the result runs by itself. nfrun.pnk loads the bytecode, as nanoFahr's fileScript.sml defines loading, and runs it on the VM proved in HOL4. This file reads the bytecode out of the executable, answers the foreign calls nfrun.pnk makes, and exits. It moves bytes and decides nothing about the file. The program is still inside the sandbox, as it would be under any host, and this host offers it only these capabilities: 1 hostio: write the input bytes to stdout. Returns how many were written. 2 hostio: read up to the output limit from stdin. Returns how many were read. 6 hostio: fill the output with that many cryptographic random bytes from the operating system. Returns how many. It reads no input. 7 host: the monotonic clock in nanoseconds, from an arbitrary origin. Takes no argument. 8 host: the wall clock in nanoseconds since the Unix epoch. Takes no argument. 9 hostio: the command-line arguments, as a count then each argument's length and bytes padded to a word. A first call with no room returns the total length. 10 hostio: files, under one call whose argument word chooses the operation: open, read, write, seek, stat, mkdir, exists and remove. It is off unless MFRUN_FS_ROOT names a directory; then every path is taken within that directory and may not escape it. Returns a handle or a count when it works, or minus an error code. 11 hostio: TCP sockets, under one call whose argument word chooses the operation: connect, send, recv, close, bind, listen and accept. It is off unless MFRUN_NET_CONNECT or MFRUN_NET_LISTEN names allowed endpoints; connect is checked against MFRUN_NET_CONNECT (host:port list) and bind against MFRUN_NET_LISTEN (port list), and MFRUN_NET_LIMIT caps how many sockets are open at once. Returns a handle or a count when it works, or minus a net error code. 12 hostio: UDP datagrams, under one call whose argument word chooses the operation: bind, sendto, recvfrom and close. It is gated by the same MFRUN_NET_* settings as capability 11. A datagram carries its peer address alongside its payload in the I/O buffer. Built with MF_WINDOW, for programs that ask for a window, it also offers the three in mfwindow.h. That build links raylib, so a program that only prints does not carry it. Built with MF_DRAW, for programs that render through FahrGPU, it also offers capability 14 in mfdraw.h: the guest hands it a FahrGPU command buffer, the host checks it, rasterises it and writes the frame as a PPM. That build links fahrdraw, so a program that only prints does not carry it. Exit status is the program's own, modulo 256. If it does not halt, a message goes to stderr and the status is 125 for a refused file and 126 for a trap. Status 2 means this file itself could not be read, or the program does not fit in memory.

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

## `clock_ns`

```c
static uint64_t clock_ns(clockid_t id);
```

The named clock in nanoseconds: monotonic from an arbitrary origin, or real time since the Unix epoch.


**Parameters**

- id - which clock, CLOCK_MONOTONIC or CLOCK_REALTIME


**Return value**

- The clock's reading in nanoseconds.

## `ffihost`

```c
void ffihost(unsigned char *c, long clen, unsigned char *a, long alen);
```

nfrun.pnk's @host, a word call: the monotonic and wall clocks, and opening a window. The machine never reaches this with a capability it did not grant.


**Parameters**

- c    - three words: the capability and the two arguments
- clen - their length
- a    - the word answered
- alen - its length


**Return value**

- None.

## `fs_err`

```c
static int64_t fs_err(void);
```

The current errno as one of the file capability's error codes, a negative number the program reads
back as a FileError. A code it does not name becomes other(code).


**Parameters**

- None.


**Return value**

- The negative error code.

## `fs_resolve`

```c
static int64_t fs_resolve(const uint8_t *p, uint64_t plen, char *out);
```

Turns a path the program gave into one under the sandbox root, written to out (PATH_MAX bytes). The
path is taken within the root, so a leading slash, a ".." component or an embedded zero is refused.
This is the interim sandbox; the access policy from fahr.config supersedes it once the launcher
passes it through.


**Parameters**

- p    - the path bytes
- plen - how many
- out  - PATH_MAX bytes for the resolved path


**Return value**

- 0 on success, or a negative error code.

## `fs_alloc`

```c
static int64_t fs_alloc(int fd);
```

Puts an open file descriptor in the handle table and returns its handle, or refuses when the table
is full.


**Parameters**

- fd - the open descriptor


**Return value**

- The handle, or -9 when no slot is free.

## `fs_get`

```c
static int fs_get(uint32_t handle);
```

The descriptor an open handle names, or -1 when the handle names no open file.


**Parameters**

- handle - the handle


**Return value**

- The descriptor, or -1.

## `fs_open`

```c
static int64_t fs_open(const uint8_t *p, uint64_t plen, uint32_t flags);
```

Opens the path within the sandbox and returns a handle. The flag bits are 1 read, 2 write, 4 append,
8 create, 16 truncate and 32 new (create and fail if it exists).


**Parameters**

- p     - the path bytes
- plen  - how many
- flags - the open-mode bits


**Return value**

- A handle, or a negative error code.

## `fs_close`

```c
static int64_t fs_close(uint32_t handle);
```

Closes an open handle and frees its slot.


**Parameters**

- handle - the handle


**Return value**

- 0 on success, or a negative error code.

## `fs_read`

```c
static int64_t fs_read(uint32_t handle, uint8_t *out, uint64_t lim, uint64_t *np);
```

Reads up to the output limit from an open handle into out, and reports how many bytes it wrote.


**Parameters**

- handle - the handle
- out    - where the bytes go
- lim    - the output limit
- np     - set to how many bytes were written


**Return value**

- The bytes read, 0 at end of file, or a negative error code.

## `fs_write`

```c
static int64_t fs_write(uint32_t handle, const uint8_t *inp, uint64_t inlen);
```

Writes the input bytes to an open handle.


**Parameters**

- handle - the handle
- inp    - the bytes
- inlen  - how many


**Return value**

- The bytes written, or a negative error code.

## `fs_seek`

```c
static int64_t fs_seek(uint32_t handle, const uint8_t *inp, uint64_t inlen, uint32_t whence);
```

Moves an open handle's position. The input is the signed offset as eight little-endian bytes, and
whence is 0 from the start, 1 from the current position or 2 from the end.


**Parameters**

- handle - the handle
- inp    - the eight offset bytes
- inlen  - how many bytes were given
- whence - where the offset is measured from


**Return value**

- The new position, or a negative error code.

## `fs_stat`

```c
static int64_t fs_stat(const uint8_t *p, uint64_t plen, uint8_t *out, uint64_t lim, uint64_t *np);
```

Writes a path's information as the blob [size: 8 bytes][isDir: 1 byte][mtime: 8 bytes], all
little-endian, when the output has room, and reports the blob's length so a first call with no room
can size the buffer.


**Parameters**

- p    - the path bytes
- plen - how many
- out  - where the blob goes
- lim  - the output limit
- np   - set to how many bytes were written


**Return value**

- The blob's length, or a negative error code.

## `fs_mkdir`

```c
static int64_t fs_mkdir(const uint8_t *p, uint64_t plen);
```

Makes a directory within the sandbox.


**Parameters**

- p    - the path bytes
- plen - how many


**Return value**

- 0 on success, or a negative error code.

## `fs_exists`

```c
static int64_t fs_exists(const uint8_t *p, uint64_t plen);
```

Whether a path exists within the sandbox.


**Parameters**

- p    - the path bytes
- plen - how many


**Return value**

- 1 when it exists, 0 when it does not, or a negative error code for any other trouble.

## `fs_remove`

```c
static int64_t fs_remove(const uint8_t *p, uint64_t plen);
```

Removes a file or an empty directory within the sandbox.


**Parameters**

- p    - the path bytes
- plen - how many


**Return value**

- 0 on success, or a negative error code.

## `fs_dispatch`

```c
static int64_t fs_dispatch(uint64_t arg, const uint8_t *inp, uint64_t inlen, uint8_t *out, uint64_t lim, uint64_t *np);
```

Runs one file operation. The argument word is op | flags << 8 | handle << 16: its low byte chooses
the operation, the next byte carries the open-mode or whence bits, and the rest is an open handle.


**Parameters**

- arg   - the operation word
- inp   - the input bytes (a path, the data to write, or a seek offset)
- inlen - how many
- out   - where output bytes go (data read, or a stat blob)
- lim   - the output limit
- np    - set to how many output bytes were written


**Return value**

- A handle or a count when it works, or a negative error code.

## `net_err`

```c
static int64_t net_err(void);
```

The current errno as one of the net capabilities' error codes, a negative number the program reads
back as a NetError. A code it does not name becomes other(code).


**Parameters**

- None.


**Return value**

- The negative error code.

## `net_portof`

```c
static uint16_t net_portof(const struct sockaddr_storage *ss);
```

The port a resolved address holds, in host byte order.


**Parameters**

- ss - the address


**Return value**

- The port.

## `net_parse_addr`

```c
static int64_t net_parse_addr(const uint8_t *p, uint64_t plen, struct sockaddr_storage *ss, socklen_t *slen, uint64_t *blen);
```

Reads an address blob [family:u8][port:u16 LE][addrlen:u8][addr bytes] into a socket address. Family 4
is IPv4 with a 4-byte address (an 8-byte blob), family 6 is IPv6 with a 16-byte address (a 20-byte
blob). No name is resolved here: the address is numeric, as the net ABI requires.


**Parameters**

- p    - the blob bytes
- plen - how many bytes are available
- ss   - the address to fill
- slen - set to the address's length
- blen - set to the blob's length, so a datagram's payload can be found past it


**Return value**

- 0 on success, or -11 for a malformed address.

## `net_make_addr`

```c
static uint64_t net_make_addr(const struct sockaddr_storage *ss, uint8_t *out, uint64_t lim, uint64_t *np);
```

Writes a peer address as the same blob shape net_parse_addr reads, when the output has room, and
reports the blob's length either way.


**Parameters**

- ss  - the peer address
- out - where the blob goes
- lim - the output limit
- np  - set to how many bytes were written


**Return value**

- The blob's length.

## `net_list_has`

```c
static int net_list_has(const char *list, const char *item);
```

Whether a comma-, space- or tab-separated list names an item exactly. An empty or unset list names
nothing, so the default is to deny.


**Parameters**

- list - the list, or NULL
- item - the item to find


**Return value**

- 1 when the list names the item, 0 when it does not.

## `net_hostport`

```c
static void net_hostport(const struct sockaddr_storage *ss, char *buf, size_t n);
```

Renders an address as the "numeric-host:port" string the allowlist is matched against.


**Parameters**

- ss  - the address
- buf - where the string goes
- n   - its capacity


**Return value**

- None.

## `net_nosigpipe`

```c
static void net_nosigpipe(int fd);
```

Keeps a write to a closed peer from raising SIGPIPE on the systems that offer the per-socket option;
the rest are covered by the global ignore set in main.


**Parameters**

- fd - the socket


**Return value**

- None.

## `net_alloc`

```c
static int64_t net_alloc(int fd);
```

Puts an open socket in the handle table and returns its handle, or refuses when the table is full or
the open-socket limit is reached.


**Parameters**

- fd - the open socket


**Return value**

- The handle, or -9 when no slot is free or the limit is reached.

## `net_get`

```c
static int net_get(uint32_t handle);
```

The socket an open handle names, or -1 when the handle names no open socket.


**Parameters**

- handle - the handle


**Return value**

- The socket, or -1.

## `net_close`

```c
static int64_t net_close(uint32_t handle);
```

Closes an open socket handle and frees its slot.


**Parameters**

- handle - the handle


**Return value**

- 0 on success, or a negative error code.

## `net_bind_socket`

```c
static int64_t net_bind_socket(int type, const uint8_t *inp, uint64_t inlen);
```

Opens a socket of the given type, binds it to the local address the input blob names after checking
the port against the listen allowlist, and returns its handle. Shared by TCP bind and UDP bind.


**Parameters**

- type  - SOCK_STREAM or SOCK_DGRAM
- inp   - the local address blob
- inlen - how many bytes


**Return value**

- A handle, or a negative error code.

## `net_tcp_dispatch`

```c
static int64_t net_tcp_dispatch(uint64_t arg, const uint8_t *inp, uint64_t inlen, uint8_t *out, uint64_t lim, uint64_t *np);
```

Runs one TCP operation. The argument word is op | flags << 8 | handle << 16: its low byte chooses the
operation (1 connect, 2 send, 3 recv, 4 close, 5 bind, 6 listen, 7 accept) and the rest is an open
handle for the operations that act on one.


**Parameters**

- arg   - the operation word
- inp   - the input bytes (an address blob, data to send, or a listen backlog)
- inlen - how many
- out   - where output bytes go (received data, or an accepted peer address)
- lim   - the output limit
- np    - set to how many output bytes were written


**Return value**

- A handle or a count when it works, or a negative error code.

## `net_udp_dispatch`

```c
static int64_t net_udp_dispatch(uint64_t arg, const uint8_t *inp, uint64_t inlen, uint8_t *out, uint64_t lim, uint64_t *np);
```

Runs one UDP operation. The argument word is op | flags << 8 | handle << 16: its low byte chooses the
operation (1 bind, 2 sendto, 3 recvfrom, 4 close). sendto takes [address blob][payload] as input;
recvfrom writes [address blob][payload] as output.


**Parameters**

- arg   - the operation word
- inp   - the input bytes (a local address blob, or a peer address blob then a payload)
- inlen - how many
- out   - where output bytes go (a peer address blob then the received payload)
- lim   - the output limit
- np    - set to how many output bytes were written


**Return value**

- A handle or a count when it works, or a negative error code.

## `ffihostio`

```c
void ffihostio(unsigned char *c, long clen, unsigned char *a, long alen);
```

nfrun.pnk's @hostio, a byte call: writing to stdout, reading from stdin, the host's entropy, the command-line arguments, and the window's.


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

- argc - the count, for capability 9
- argv - argv[0] for messages, and all of them for capability 9


**Return value**

- One of the statuses at the top of this file, when the bytecode cannot be found or the heap cannot be had.
