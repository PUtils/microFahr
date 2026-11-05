/* The window capabilities of the runner, for programs that ask for them. */
#ifndef MFWINDOW_H
#define MFWINDOW_H

#include <stdint.h>

enum { MF_CAP_WINDOW_OPEN = 3, MF_CAP_WINDOW_SHOW = 4, MF_CAP_POLL_EVENT = 5 };
enum { MF_EVENT_QUIT = 1, MF_EVENT_KEY = 2, MF_EVENT_MOUSE = 3 };
enum { MF_EVENT_BYTES = 32 };

uint64_t mf_window_open(uint64_t w, uint64_t h);
uint64_t mf_window_show(const uint8_t *rgba, uint64_t len);
uint64_t mf_poll_event(uint8_t *out, uint64_t limit, uint64_t *out_len);
void mf_window_close(void);

#endif
