/* The host side of capability 14, the FahrGPU render seam (ENOUGH! slice-3). The guest hands this capability the words of one tick's
   FahrGPU command buffer; this file checks them with fahrdraw's fd_check, rasterises the checked words to pixels through fd_raster, and
   writes the frame as a PPM. The words→pixels entry fd_raster is the trusted base's only new C: fahrdraw's checker and raster kernel are
   proved (fahrdraw/hol), so the glue here never does more than run a proved kernel on a checked buffer. See host/mfdraw.h.

   The PPM goes to tickNNN.ppm, NNN counting up from 000 across the run, in the directory MFRUN_DRAW_DIR names, or the current directory.
   Decision 2 of the seam design writes pixels only to the file, never back to the guest, so the capability answers a word count and
   leaves the I/O buffer's output empty. */
#include "mfdraw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fahrdraw.h"

/* Memory for fahrdraw's command buffers. fd_check only reads the words it is given, but fd_init must run before any fd_ call. */
#define MF_DRAW_HEAP (16ULL << 20)

/* write_ppm
 *
 *   static int write_ppm(const char *path, const uint32_t *px, uint32_t width, uint32_t height);
 *
 * Writes width x height premultiplied-RGBA pixels, as fd_rgba packs them, to a binary PPM (P6): the red, green and blue of each pixel,
 * the alpha dropped. The host runs little-endian, so each pixel's low three bytes are already red, green, blue in order.
 *
 * Parameters
 *   path   - the file to write
 *   px     - the pixels, width * height of them
 *   width  - the image width
 *   height - the image height
 *
 * Return value
 *   0 on success, nonzero if the file could not be written in full.
 */
static int write_ppm(const char *path, const uint32_t *px, uint32_t width, uint32_t height)
{
    const uint8_t *bytes = (const uint8_t *)px;
    uint64_t count = (uint64_t)width * (uint64_t)height;
    uint64_t i;
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        return -1;
    }
    if (fprintf(f, "P6\n%u %u\n255\n", width, height) < 0) {
        fclose(f);
        return -1;
    }
    for (i = 0; i < count; i = i + 1) {
        if (fwrite(bytes + i * 4, 1, 3, f) != 3) {
            fclose(f);
            return -1;
        }
    }
    return fclose(f) == 0 ? 0 : -1;
}

/* mf_draw
 *
 *   uint64_t mf_draw(const uint8_t *words, uint64_t len);
 *
 * The capability-14 body. Takes the bytes the program sent -- a whole number of little-endian 32-bit FahrGPU command words -- checks
 * them with fd_check, rasterises them through fd_raster, and writes the frame to the next tickNNN.ppm. A buffer fd_check rejects, or a
 * frame that cannot be rasterised or written, draws nothing. The words are copied to an aligned buffer before the cast to uint32_t.
 *
 * Parameters
 *   words - the command words as bytes, from the I/O buffer
 *   len   - their length in bytes
 *
 * Return value
 *   The number of words drawn, or 0 when the buffer was rejected or the frame could not be produced.
 */
uint64_t mf_draw(const uint8_t *words, uint64_t len)
{
    static int inited;
    static unsigned tick;
    uint32_t *buf;
    uint32_t *px;
    size_t n;
    fd_info info;
    uint64_t pixels;
    const char *dir;
    char path[4096];

    if (len == 0 || (len & 3) != 0) {
        fprintf(stderr, "mfrun: draw: a command buffer is a whole number of 32-bit words\n");
        return 0;
    }
    n = (size_t)(len / 4);
    if (!inited) {
        if (fd_init(MF_DRAW_HEAP) != FD_OK) {
            fprintf(stderr, "mfrun: draw: fahrdraw would not start\n");
            return 0;
        }
        inited = 1;
    }
    buf = malloc(n * sizeof(uint32_t));
    if (buf == NULL) {
        fprintf(stderr, "mfrun: draw: out of memory\n");
        return 0;
    }
    memcpy(buf, words, (size_t)len);
    if (fd_check(buf, n, 0, &info) != FD_OK) {
        fprintf(stderr, "mfrun: draw: the command buffer was rejected\n");
        free(buf);
        return 0;
    }
    pixels = (uint64_t)info.width * (uint64_t)info.height;
    px = malloc((size_t)pixels * sizeof(uint32_t));
    if (px == NULL) {
        fprintf(stderr, "mfrun: draw: out of memory\n");
        free(buf);
        return 0;
    }
    if (fd_raster(buf, n, info.width, info.height, px) != 0) {
        fprintf(stderr, "mfrun: draw: the FahrGPU rasteriser is not linked or refused the buffer\n");
        free(px);
        free(buf);
        return 0;
    }
    dir = getenv("MFRUN_DRAW_DIR");
    if (dir == NULL || dir[0] == '\0') {
        dir = ".";
    }
    snprintf(path, sizeof path, "%s/tick%03u.ppm", dir, tick);
    if (write_ppm(path, px, info.width, info.height) != 0) {
        fprintf(stderr, "mfrun: draw: cannot write %s\n", path);
        free(px);
        free(buf);
        return 0;
    }
    tick = tick + 1;
    free(px);
    free(buf);
    return (uint64_t)n;
}
