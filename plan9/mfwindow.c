/* host/mfwindow.h's window on Plan 9: the rio window the runner is started in, drawn with libdraw, with input from event(2). Host code,
   outside the sandbox and outside the proofs, kept small as host/mfwindow.c is. Everything these functions read comes from the
   program, so nothing here trusts a size.

   The frame is loaded into an image of the frame's size, scaled up by a whole number to fill as much of the window as it can, and
   drawn centred. A frame is shown at most 60 times a second, as raylib's SetTargetFPS(60) paces host/mfwindow.c. Del, q, or deleting
   the window gives a quit; other keys and button 1 give key and mouse events, as host/mfwindow.c does.

   Deleting the window: rio posts "hangup" to the window's processes and then takes its files away. event(2)'s own note handler
   exits on any note that is not a trap, so this file's handler is registered first, and takes the hangup as a quit. After a quit,
   nothing here reads events again. event(2) calls the display's error function when its files fail and does not expect it to
   return, so a failure inside an event call jumps back out of that call. */
#include "mfwindow.h"
#include <draw.h>
#include <event.h>
#include <keyboard.h>

#define MAX_SIDE 16384
#define FRAME_NS (1000000000LL / 60)

static int opened;
static int width;
static int height;
static int scale;
static int quit;
static int quit_told;
static Image *frame;
static uchar *big;
static vlong last;
static vlong first;
static vlong drawing;
static uvlong shown;
static int hashing;
static int inevents;
static jmp_buf evjmp;

static void hash(const uint8_t*, uint64_t);

/* libdraw's error handler: once the window is gone, a draw fails. That is a quit, not a crash. Inside an event call, the call
   cannot go on, so this leaves it. */
static void
drawfail(Display *d, char *msg)
{
	USED(d, msg);
	quit = 1;
	if(inevents){
		inevents = 0;
		longjmp(evjmp, 1);
	}
}

/* rio posts "hangup" when the window is deleted. */
static int
deleted(void *v, char *note)
{
	USED(v);
	if(strcmp(note, "hangup") == 0){
		quit = 1;
		return 1;
	}
	return 0;
}

/* The largest whole-number scale at which the frame fits the window, and the image the scaled frame is loaded into. */
static void
fit(void)
{
	int s, w, h;

	w = Dx(screen->r);
	h = Dy(screen->r);
	s = 1;
	while(width * (s + 1) <= w && height * (s + 1) <= h)
		s++;
	if(s == scale && frame != nil)
		return;
	scale = s;
	if(frame != nil)
		freeimage(frame);
	free(big);
	frame = allocimage(display, Rect(0, 0, width * scale, height * scale), XBGR32, 0, DBlack);
	big = malloc(width * scale * height * scale * 4);
	if(frame == nil || big == nil)
		quit = 1;
}

void
eresized(int new)
{
	if(new && getwindow(display, Refnone) < 0){
		quit = 1;
		return;
	}
	draw(screen, screen->r, display->black, nil, ZP);
	fit();
}

uint64_t
mf_window_open(uint64_t w, uint64_t h)
{
	if(opened || w == 0 || h == 0 || w > MAX_SIDE || h > MAX_SIDE)
		return (uint64_t)-1;
	width = w;
	height = h;
	atnotify(deleted, 1);
	if(initdraw(drawfail, nil, "microfahr") < 0)
		return (uint64_t)-1;
	einit(Emouse | Ekeyboard);
	hashing = getenv("MF_HASH") != nil;
	opened = 1;
	eresized(0);
	first = nsec();
	last = first;
	return 0;
}

uint64_t
mf_window_show(const uint8_t *rgba, uint64_t len)
{
	Rectangle r;
	uchar *p;
	uint32_t *src, *dst;
	int x, y, i, j, bw;
	vlong now;

	if(!opened || len != (uint64_t)width * height * 4)
		return (uint64_t)-1;
	if(hashing)
		hash(rgba, len);
	if(quit || frame == nil)
		return 0;
	now = nsec();
	/* The program's bytes are r, g, b, a, which is XBGR32 in memory: the first byte is the lowest of a little-endian word. */
	p = (uchar*)rgba;
	if(scale > 1){
		bw = width * scale;
		for(y = 0; y < height; y++){
			src = (uint32_t*)(rgba + y * width * 4);
			dst = (uint32_t*)(big + (y * scale) * bw * 4);
			for(x = 0; x < width; x++)
				for(i = 0; i < scale; i++)
					dst[x * scale + i] = src[x];
			for(j = 1; j < scale; j++)
				memmove(big + (y * scale + j) * bw * 4, dst, bw * 4);
		}
		p = big;
	}
	if(loadimage(frame, frame->r, p, Dx(frame->r) * Dy(frame->r) * 4) < 0){
		quit = 1;
		return 0;
	}
	r = rectaddpt(frame->r, addpt(screen->r.min, Pt((Dx(screen->r) - Dx(frame->r)) / 2, (Dy(screen->r) - Dy(frame->r)) / 2)));
	draw(screen, r, frame, nil, ZP);
	flushimage(display, 1);
	shown++;
	drawing += nsec() - now;
	now = nsec();
	if(now - last < FRAME_NS)
		sleep((FRAME_NS - (now - last)) / 1000000);
	last = nsec();
	return 0;
}

/* MF_HASH: each frame's 32-bit FNV-1a, "frame N HASH" on fd 2, as host/mfrecord.c writes it, to compare with build/mfrun_record. */
static void
hash(const uint8_t *b, uint64_t len)
{
	static uvlong n;
	uint32_t h;
	uint64_t i;

	h = 2166136261U;
	for(i = 0; i < len; i++)
		h = (h ^ b[i]) * 16777619U;
	fprint(2, "frame %llud %08ux\n", n++, h);
}

static void
put_word(uint8_t *out, int index, vlong value)
{
	int i;

	for(i = 0; i < 8; i++)
		out[index * 8 + i] = (uvlong)value >> (8 * i);
}

/* The next key or button-1 press, or 0 when there is none; Del and q set quit instead. */
static uint64_t
next_event(uint8_t *out)
{
	Mouse m;
	int key;

	while(!quit && ecankbd()){
		key = ekbd();
		if(key == Kdel || key == 'q'){
			quit = 1;
			return 0;
		}
		put_word(out, 0, MF_EVENT_KEY);
		put_word(out, 1, key);
		return 1;
	}
	while(!quit && ecanmouse()){
		m = emouse();
		if((m.buttons & 1) && ptinrect(m.xy, screen->r) && scale > 0){
			put_word(out, 0, MF_EVENT_MOUSE);
			put_word(out, 2, (m.xy.x - screen->r.min.x - (Dx(screen->r) - width * scale) / 2) / scale);
			put_word(out, 3, (m.xy.y - screen->r.min.y - (Dy(screen->r) - height * scale) / 2) / scale);
			return 1;
		}
	}
	return 0;
}

uint64_t
mf_poll_event(uint8_t *out, uint64_t limit, uint64_t *out_len)
{
	uint64_t r;

	*out_len = 0;
	if(!opened || limit < MF_EVENT_BYTES)
		return (uint64_t)-1;
	memset(out, 0, MF_EVENT_BYTES);
	*out_len = MF_EVENT_BYTES;
	r = 0;
	if(!quit && setjmp(evjmp) == 0){
		inevents = 1;
		r = next_event(out);
		inevents = 0;
	}
	if(r == 0 && quit && !quit_told){
		quit_told = 1;
		put_word(out, 0, MF_EVENT_QUIT);
		r = 1;
	}
	return r;
}

/* -s: how many frames were shown, and how fast. */
void
mf_window_stats(void)
{
	vlong t;

	t = nsec() - first;
	if(opened && t > 0)
		fprint(2, "%llud frames in %lld.%03lld s: %lld.%03lld frames a second, %lld%% of the time drawing\n", shown,
			t / 1000000000LL, t / 1000000LL % 1000, (vlong)(shown * 1000000000ULL / t), (vlong)(shown * 1000000000000ULL / t % 1000),
			drawing * 100 / t);
}

void
mf_window_close(void)
{
	if(opened){
		closedisplay(display);
		opened = 0;
	}
}
