/* The runner for Plan 9 (9front): host/mfrun.c's capabilities and exit statuses, around nanoFahr's C VM, web/nf_vm.c, loaded by
   web/nfweb.c as the web page loads it. CakeML has no Plan 9 output, so the proved runner host/mfrun.c carries cannot run here; this
   VM is the one a web page runs, tested and not proved (nanoFahr's docs/plan9.md). This file is what nfweb.c imports from its page.

   The program is the bytecode mfc --nfb writes, named on the command line, or the end of this executable when it was built as mfc
   builds programs: the runner, then the bytecode, then its length in 8 little-endian bytes, then MF_MAGIC (host/mfrun.h).

   Capabilities, as host/mfrun.c built with MF_WINDOW:
     1  hostio: write the input bytes to fd 1.
     2  hostio: read up to the output limit from fd 0.
     3, 4, 5  the window of host/mfwindow.h, in a rio window (mfwindow.c here).

   The exit status is the halt value in decimal, empty for 0, as Plan 9 has string statuses; "stopped" after a trap, "refused" for a
   refused program, and "memory" when it does not fit. -s prints the frames shown and the rate on fd 2 at the end. */
#include "nf_vm.h"
#include "mfrun.h"
#include "mfwindow.h"

#define TABLE_LEN 16
#define CHUNK (1L << 30)

int nfw_start(const uint8_t *file, uint64_t len, uint64_t fuel, const uint8_t *allow, uint64_t allow_len, const uint64_t *limits);
int nfw_run(uint64_t steps);
void mf_window_stats(void);

static char *name;
static int stats;

static char *
parse_error(uint64_t r)
{
	switch((int)r){
	case 1: return "shorter than a header";
	case 2: return "not nanoFahr bytecode";
	case 3: return "a version this runner cannot run";
	case 4: return "asks for more than the limits allow";
	case 5: return "more data than memory";
	case 6: return "its sections do not fill the bytecode exactly";
	case 7: return "its capabilities are not strictly increasing";
	case 8: return "it requests a capability this host does not offer";
	case 9: return "it needs a module this host does not offer";
	}
	return "unknown error";
}

static char *
status_name(uint64_t s)
{
	switch((int)s){
	case 2: return "jump outside the code";
	case 3: return "illegal instruction";
	case 4: return "memory access out of bounds, which can be the stack running out";
	case 5: return "division by zero";
	case 6: return "capability not held";
	case 7: return "out of fuel";
	case 8: return "transfer larger than the I/O buffer";
	case 9: return "host fault";
	}
	return "unknown status";
}

static void
stop(char *status)
{
	if(stats)
		mf_window_stats();
	mf_window_close();
	exits(status);
}

uint64_t
nfw_host(uint32_t cap, uint64_t a0, uint64_t a1)
{
	if(cap == MF_CAP_WINDOW_OPEN)
		return mf_window_open(a0, a1);
	return 0;
}

uint64_t
nfw_hostio(uint32_t cap, uint64_t arg, uint8_t *buf, uint64_t in_len, uint64_t out_limit, uint64_t *out_len)
{
	uint64_t done;
	long k, r;

	USED(arg);
	*out_len = 0;
	switch(cap){
	case 1:
		for(done = 0; done < in_len; done += r){
			k = in_len - done > CHUNK ? CHUNK : (long)(in_len - done);
			r = write(1, buf + done, k);
			if(r <= 0)
				break;
		}
		return done;
	case 2:
		for(done = 0; done < out_limit; done += r){
			k = out_limit - done > CHUNK ? CHUNK : (long)(out_limit - done);
			r = readn(0, buf + done, k);
			if(r <= 0)
				break;
			if(r < k){
				done += r;
				break;
			}
		}
		*out_len = done;
		return done;
	case MF_CAP_WINDOW_SHOW:
		return mf_window_show(buf, in_len);
	case MF_CAP_POLL_EVENT:
		return mf_poll_event(buf, out_limit, out_len);
	}
	return 0;
}

void
nfw_done(uint32_t kind, uint64_t x, uint64_t y, uint64_t pc)
{
	if(kind == 0 && x == NF_HALTED)
		stop(y == 0 ? nil : smprint("%llud", y));
	if(kind == 0){
		fprint(2, "%s: stopped at instruction %llud: %s\n", name, pc, status_name(x));
		stop("stopped");
	}
	if(kind == 1){
		fprint(2, "%s: refused: %s\n", name, parse_error(x));
		stop("refused");
	}
	fprint(2, "%s: out of memory: the program does not fit\n", name);
	stop("memory");
}

/* The whole of a file. */
static uchar *
slurp(char *path, uint64_t *len)
{
	uchar *b;
	long n, room, have;
	int fd;

	fd = open(path, OREAD);
	if(fd < 0)
		return nil;
	room = 1 << 20;
	have = 0;
	b = malloc(room);
	while(b != nil && (n = read(fd, b + have, room - have)) > 0){
		have += n;
		if(have == room){
			room *= 2;
			b = realloc(b, room);
		}
	}
	close(fd);
	*len = have;
	return b;
}

/* The bytecode at the end of this executable, as mfc packs it, or nil. /proc/N/text is the file the process runs. */
static uchar *
packed(uint64_t *len)
{
	uchar *self;
	uint64_t self_len, n;
	int i;

	self = slurp(smprint("/proc/%d/text", getpid()), &self_len);
	if(self == nil || self_len < MF_TRAILER || memcmp(self + self_len - 8, MF_MAGIC, 8) != 0)
		return nil;
	n = 0;
	for(i = 7; i >= 0; i--)
		n = n << 8 | self[self_len - MF_TRAILER + i];
	if(n > self_len - MF_TRAILER)
		return nil;
	*len = n;
	return self + self_len - MF_TRAILER - n;
}

static void
usage(void)
{
	fprint(2, "usage: %s [-s] [program.nfb]\n", name);
	exits("usage");
}

void
main(int argc, char *argv[])
{
	uchar allow[TABLE_LEN];
	uchar *file;
	uint64_t len;

	/* nanoFahr's nf_vm.h, rule 7: round to nearest and no float traps, which Plan 9 turns on for amd64 processes. */
	setfcr((getfcr() & ~(FPINVAL | FPZDIV | FPOVFL | FPUNFL | FPINEX | FPRMASK)) | FPRNR);
	name = argv0 = argv[0];
	ARGBEGIN{
	case 's':
		stats = 1;
		break;
	default:
		usage();
	}ARGEND
	if(argc > 1)
		usage();
	if(argc == 1){
		file = slurp(argv[0], &len);
		if(file == nil){
			fprint(2, "%s: %s: %r\n", name, argv[0]);
			exits("open");
		}
		name = argv[0];
	}else{
		file = packed(&len);
		if(file == nil){
			fprint(2, "%s: holds no program: name a program.nfb\n", name);
			exits("refused");
		}
	}
	memset(allow, 0, sizeof allow);
	allow[1] = 1;
	allow[2] = 1;
	allow[MF_CAP_WINDOW_OPEN] = 1;
	allow[MF_CAP_WINDOW_SHOW] = 1;
	allow[MF_CAP_POLL_EVENT] = 1;
	/* All the fuel there is, and nfweb.c's limits for microFahr's runner. */
	if(nfw_start(file, len, ~0ULL, allow, TABLE_LEN, nil))
		while(nfw_run(1ULL << 24))
			;
	fprint(2, "%s: the runner ended without reporting\n", name);
	exits("memory");
}
