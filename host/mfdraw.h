/* The draw capability of the runner: the FahrGPU render seam.

   A program builds one tick's FahrGPU command buffer in the guest (a header, a clear, a rectangle per set cell -- the word format
   fahrdraw's fd_* calls produce) and hands those words to capability 14. The host checks them with fahrdraw's fd_check, so the raster
   kernel only ever runs a buffer the checker accepts; rasterises the checked words to pixels through the FahrGPU entry fd_raster; and
   writes the frame as a PPM. It never sees guest memory: like print and read, it works through the I/O buffer alone.

   Present only in the MF_DRAW build, which links fahrdraw's libfahrdraw.a and the rasteriser, so a program that only prints does not
   carry them. */
#ifndef MFDRAW_H
#define MFDRAW_H

#include <stddef.h>
#include <stdint.h>

enum { MF_CAP_DRAW = 14 };

uint64_t mf_draw(const uint8_t *words, uint64_t len);
int fd_raster(const uint32_t *words, size_t n, uint32_t width, uint32_t height, uint32_t *px);

#endif
