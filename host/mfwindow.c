/* A window, for programs that ask for one, built on raylib. This is host code, outside the sandbox and outside the proofs, and it is kept small for that reason.
   The program only hands over finished frames and is told about input. Everything these functions read comes from the program, so nothing here trusts a size. */
#include <stdint.h>
#include "raylib.h"
#include "mfwindow.h"

#define MAX_SIDE 16384

static int opened;
static int width;
static int height;
static int quit_told;
static Texture2D frame;

/* mf_window_open
 *
 *   uint64_t mf_window_open(uint64_t w, uint64_t h);
 *
 * Opens the window, with a frame of the size asked for, shown as large as fits at a whole-number scale. A window can be resized afterwards.
 *
 * Parameters
 *   w - the frame's width in pixels
 *   h - the frame's height in pixels
 *
 * Return value
 *   0, or the word for -1 if the size is unreasonable, one is already open, or the system would not open it.
 */
uint64_t mf_window_open(uint64_t w, uint64_t h)
{
    Image blank;
    int scale = 1;
    if (opened || w == 0 || h == 0 || w > MAX_SIDE || h > MAX_SIDE) {
        return (uint64_t)-1;
    }
    width = (int)w;
    height = (int)h;
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(width, height, "MicroFahr");
    if (!IsWindowReady()) {
        return (uint64_t)-1;
    }
    {
        int monitor = GetCurrentMonitor();
        int screen_w = GetMonitorWidth(monitor);
        int screen_h = GetMonitorHeight(monitor);
        while (width * (scale + 1) <= screen_w * 3 / 4 && height * (scale + 1) <= screen_h * 3 / 4) {
            scale = scale + 1;
        }
        SetWindowSize(width * scale, height * scale);
        SetWindowPosition((screen_w - width * scale) / 2, (screen_h - height * scale) / 2);
    }
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    blank = GenImageColor(width, height, BLACK);
    frame = LoadTextureFromImage(blank);
    UnloadImage(blank);
    SetTextureFilter(frame, TEXTURE_FILTER_POINT);
    opened = 1;
    return 0;
}

/* mf_window_show
 *
 *   uint64_t mf_window_show(const uint8_t *rgba, uint64_t len);
 *
 * Shows a finished frame, scaled to the window, and waits for the next frame, so a program needs no clock.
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
    Rectangle from;
    Rectangle to;
    if (!opened || len != (uint64_t)width * (uint64_t)height * 4) {
        return (uint64_t)-1;
    }
    UpdateTexture(frame, rgba);
    from = (Rectangle){0.0f, 0.0f, (float)width, (float)height};
    to = (Rectangle){0.0f, 0.0f, (float)GetScreenWidth(), (float)GetScreenHeight()};
    BeginDrawing();
    DrawTexturePro(frame, from, to, (Vector2){0.0f, 0.0f}, 0.0f, WHITE);
    EndDrawing();
    return 0;
}

/* put_word
 *
 *   static void put_word(uint8_t *out, int index, int64_t value);
 *
 * Writes one field of an Event, as MicroFahr lays out an i64.
 *
 * Parameters
 *   out   - the event's bytes
 *   index - which field
 *   value - its value
 *
 * Return value
 *   None.
 */
static void put_word(uint8_t *out, int index, int64_t value)
{
    int i;
    for (i = 0; i < 8; i = i + 1) {
        out[index * 8 + i] = (uint8_t)(((uint64_t)value >> (8 * i)) & 255);
    }
}

/* mf_poll_event
 *
 *   uint64_t mf_poll_event(uint8_t *out, uint64_t limit, uint64_t *out_len);
 *
 * Takes the next input event, written as struct Event { i64 kind; i64 key; i64 x; i64 y; }. Closing the window gives a quit, once and then not again.
 *
 * Parameters
 *   out     - where to write it
 *   limit   - how many bytes there is room for
 *   out_len - receives how many were written
 *
 * Return value
 *   1 if there was an event, 0 if not, or the word for -1 if no window is open or there is no room for an Event.
 */
uint64_t mf_poll_event(uint8_t *out, uint64_t limit, uint64_t *out_len)
{
    int key;
    int i;
    *out_len = 0;
    if (!opened || limit < MF_EVENT_BYTES) {
        return (uint64_t)-1;
    }
    for (i = 0; i < MF_EVENT_BYTES; i = i + 1) {
        out[i] = 0;
    }
    *out_len = MF_EVENT_BYTES;
    if (WindowShouldClose() && !quit_told) {
        quit_told = 1;
        put_word(out, 0, MF_EVENT_QUIT);
        return 1;
    }
    key = GetKeyPressed();
    if (key != 0) {
        put_word(out, 0, MF_EVENT_KEY);
        put_word(out, 1, key);
        return 1;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        put_word(out, 0, MF_EVENT_MOUSE);
        put_word(out, 2, GetMouseX() * width / GetScreenWidth());
        put_word(out, 3, GetMouseY() * height / GetScreenHeight());
        return 1;
    }
    return 0;
}

/* mf_window_close
 *
 *   void mf_window_close(void);
 *
 * Closes the window, if one is open.
 *
 * Parameters
 *   None.
 *
 * Return value
 *   None.
 */
void mf_window_close(void)
{
    if (opened) {
        UnloadTexture(frame);
        CloseWindow();
        opened = 0;
    }
}
