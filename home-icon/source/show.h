// SPDX-License-Identifier: GPL-2.0-only
// What is on the screen while nuplay-home works: NUPlay's own screens, drawn by it before it started this (the whole screen, then
// its window once for each step and once for the way back), and over them a bar that never stops moving, so that it can be seen
// that the console isn't hung.
#include <math.h>
#include <stdint.h>
#include <string.h>

typedef struct { char magic[8]; uint32_t w, h, x, y, pw, ph, n, bx, by, bw, bh, color; } Frames;
#define FRAMES_MAGIC "NUPHOME2"
#define FRAMES_PX(f) ((size_t)(f).w * (f).h + (size_t)(f).pw * (f).ph * (f).n)

static int frames_ok(const Frames *f) {
    return !memcmp(f->magic, FRAMES_MAGIC, 8) && f->w == 1920 && f->h == 1080 && f->pw && f->ph && f->pw <= f->w && f->ph <= f->h &&
           f->x <= f->w - f->pw && f->y <= f->h - f->ph && f->n >= 2 && f->n <= 8 && f->bh >= 4 && f->bh <= f->ph && f->bw > f->bh &&
           f->bw <= f->pw && f->bx >= f->x && f->by >= f->y && f->bx - f->x <= f->pw - f->bw && f->by - f->y <= f->ph - f->bh;
}

static uint32_t show_mix(uint32_t a, uint32_t b, float t) {
    uint32_t o = 0xff000000u;
    for (int s = 0; s < 24; s += 8) o |= (uint32_t)((float)(a >> s & 255) * (1 - t) + (float)(b >> s & 255) * t + 0.5f) << s;
    return o;
}

// `full` of the bar (0 to 1), at `ms`: a light goes along it all the time, dimmer over what is left to fill.
static void show_bar(uint32_t *px, int stride, const Frames *f, float full, uint64_t ms) {
    float r = (float)f->bh / 2, end = (float)f->bh + ((float)f->bw - (float)f->bh) * full;
    float at = (float)(ms % 1600) / 1600 * ((float)f->bw + 360) - 180;
    for (uint32_t y = 0; y < f->bh; y++)
        for (uint32_t x = 0; x < f->bw; x++) {
            float dy = (float)y + 0.5f - r, qx = (float)x + 0.5f, cover[2];
            for (int k = 0; k < 2; k++) {  // (the whole bar, and what is filled)
                float to = k ? end : (float)f->bw, cx = qx < r ? r : qx > to - r ? to - r : qx;
                float c = r + 0.5f - sqrtf((qx - cx) * (qx - cx) + dy * dy);
                cover[k] = c < 0 ? 0 : c > 1 ? 1 : c;
            }
            float glow = 1 - fabsf(qx - at) / 180;
            if (glow < 0) glow = 0;
            uint32_t *p = px + (size_t)(f->by + y) * (size_t)stride + f->bx + x;
            uint32_t c = show_mix(*p, f->color, glow * glow * 0.35f * cover[0]);
            *p = show_mix(c, show_mix(f->color, 0xffffffffu, glow * glow * 0.6f), cover[1]);
        }
}

static void show_draw(uint32_t *px, int stride, const Frames *f, const uint32_t *art, int frame, float full, uint64_t ms) {
    if (frame >= (int)f->n) frame = (int)f->n - 1;
    for (uint32_t y = 0; y < f->h; y++) memcpy(px + (size_t)y * (size_t)stride, art + (size_t)y * f->w, f->w * 4);
    const uint32_t *w = art + (size_t)f->w * f->h + (size_t)f->pw * f->ph * (size_t)frame;
    for (uint32_t y = 0; y < f->ph; y++) memcpy(px + (size_t)(f->y + y) * (size_t)stride + f->x, w + (size_t)y * f->pw, f->pw * 4);
    show_bar(px, stride, f, full, ms);
}
