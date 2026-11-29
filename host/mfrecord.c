/* The window capabilities of mfwindow.h with no window, for the tests: each frame is checked as mfwindow.c checks it, and its hash is
   written to stderr, "frame N HASH", N from 0 and HASH the 32-bit FNV-1a of its bytes in hex. After MF_FRAMES frames, 60 by default,
   the next poll_event is a quit. tests/web.py compares these hashes with a web page's. Built only for the tests, never into mfc. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "mfwindow.h"

#define MAX_SIDE 16384

static int opened;
static uint64_t width;
static uint64_t height;
static uint64_t shown;
static uint64_t wanted = 60;
static int quit_told;

/* mf_window_open
 *
 *   uint64_t mf_window_open(uint64_t w, uint64_t h);
 *
 * Takes the frame's size, refusing what mfwindow.c refuses.
 *
 * Parameters
 *   w - the frame's width in pixels
 *   h - the frame's height in pixels
 *
 * Return value
 *   0, or the word for -1 if the size is unreasonable or one is already open.
 */
uint64_t mf_window_open(uint64_t w, uint64_t h)
{
    const char *frames = getenv("MF_FRAMES");
    if (opened || w == 0 || h == 0 || w > MAX_SIDE || h > MAX_SIDE) {
        return (uint64_t)-1;
    }
    if (frames != NULL) {
        wanted = strtoull(frames, NULL, 10);
    }
    width = w;
    height = h;
    opened = 1;
    return 0;
}

/* mf_window_show
 *
 *   uint64_t mf_window_show(const uint8_t *rgba, uint64_t len);
 *
 * Writes the frame's hash.
 *
 * Parameters
 *   rgba - the pixels, four bytes each, row by row from the top
 *   len  - how many bytes
 *
 * Return value
 *   0, or the word for -1 if no window is open, or the frame is not the size the window was opened with.
 */
uint64_t mf_window_show(const uint8_t *rgba, uint64_t len)
{
    uint32_t hash = 2166136261u;
    uint64_t i;
    if (!opened || len != width * height * 4) {
        return (uint64_t)-1;
    }
    for (i = 0; i < len; i = i + 1) {
        hash = (hash ^ rgba[i]) * 16777619u;
    }
    fprintf(stderr, "frame %llu %08x\n", (unsigned long long)shown, (unsigned)hash);
    shown = shown + 1;
    return 0;
}

/* mf_poll_event
 *
 *   uint64_t mf_poll_event(uint8_t *out, uint64_t limit, uint64_t *out_len);
 *
 * No event until MF_FRAMES frames have been shown, then a quit, once.
 *
 * Parameters
 *   out     - where to write the event
 *   limit   - how many bytes there is room for
 *   out_len - receives how many were written
 *
 * Return value
 *   1 for the quit, 0 for none, or the word for -1 if no window is open or there is no room for an Event.
 */
uint64_t mf_poll_event(uint8_t *out, uint64_t limit, uint64_t *out_len)
{
    int i;
    *out_len = 0;
    if (!opened || limit < MF_EVENT_BYTES) {
        return (uint64_t)-1;
    }
    for (i = 0; i < MF_EVENT_BYTES; i = i + 1) {
        out[i] = 0;
    }
    *out_len = MF_EVENT_BYTES;
    if (shown >= wanted && !quit_told) {
        quit_told = 1;
        out[0] = MF_EVENT_QUIT;
        return 1;
    }
    return 0;
}

/* mf_window_close
 *
 *   void mf_window_close(void);
 *
 * Nothing to close.
 *
 * Parameters
 *   None.
 *
 * Return value
 *   None.
 */
void mf_window_close(void)
{
    opened = 0;
}
