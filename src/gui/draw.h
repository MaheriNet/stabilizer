/* Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT */
/* Software drawing primitives for QNX Screen apps (RGBX8888 buffers). */
#ifndef STABILIZER_DRAW_H
#define STABILIZER_DRAW_H

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "font9x15.h"

typedef struct { uint32_t *px; int w, h, stride; } canvas_t;

static inline void fill(canvas_t *c, int x, int y, int w, int h, uint32_t col)
{
    for (int j = y < 0 ? 0 : y; j < y + h && j < c->h; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < c->w; i++)
            c->px[j * c->stride + i] = col;
}

static inline void frame(canvas_t *c, int x, int y, int w, int h, int th, uint32_t col)
{
    fill(c, x, y, w, th, col);
    fill(c, x, y + h - th, w, th, col);
    fill(c, x, y, th, h, col);
    fill(c, x + w - th, y, th, h, col);
}

static inline void disc(canvas_t *c, int cx, int cy, int r, uint32_t col)
{
    for (int dy = -r; dy <= r; dy++) {
        int dx = (int)sqrt((double)(r * r - dy * dy));
        fill(c, cx - dx, cy + dy, 2 * dx + 1, 1, col);
    }
}

static inline void ring(canvas_t *c, int cx, int cy, int r, int th, uint32_t col)
{
    int r0 = (r - th) * (r - th), r1 = r * r;
    for (int y = cy - r; y <= cy + r; y++)
        for (int x = cx - r; x <= cx + r; x++) {
            int d = (x - cx) * (x - cx) + (y - cy) * (y - cy);
            if (d >= r0 && d <= r1 && x >= 0 && y >= 0 && x < c->w && y < c->h)
                c->px[y * c->stride + x] = col;
        }
}

static inline void line(canvas_t *c, int x0, int y0, int x1, int y1, int th, uint32_t col)
{
    int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        fill(c, x0 - th / 2, y0 - th / 2, th, th, col);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static inline void tri(canvas_t *c, int x0, int y0, int x1, int y1, int x2, int y2, uint32_t col)
{
    int minx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    int maxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    int miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    int maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    for (int y = miny; y <= maxy; y++)
        for (int x = minx; x <= maxx; x++) {
            int e0 = (x1 - x0) * (y - y0) - (y1 - y0) * (x - x0);
            int e1 = (x2 - x1) * (y - y1) - (y2 - y1) * (x - x1);
            int e2 = (x0 - x2) * (y - y2) - (y0 - y2) * (x - x2);
            if (((e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0)) &&
                x >= 0 && y >= 0 && x < c->w && y < c->h)
                c->px[y * c->stride + x] = col;
        }
}

static inline void text(canvas_t *c, int x, int y, int scale, uint32_t col, const char *s)
{
    for (; *s; s++, x += FONT_W * scale) {
        if (*s < FONT_FIRST || *s > FONT_LAST || *s == ' ') continue;
        const uint16_t *rows = FONT9X15[*s - FONT_FIRST];
        for (int r = 0; r < FONT_H; r++)
            for (int b = 0; b < FONT_W; b++)
                if ((rows[r] >> (FONT_W - 1 - b)) & 1)
                    fill(c, x + b * scale, y + r * scale, scale, scale, col);
    }
}

static inline void text_bold(canvas_t *c, int x, int y, uint32_t col, const char *s)
{
    text(c, x, y, 1, col, s);
    text(c, x + 1, y, 1, col, s);
}

static inline int text_width(const char *s, int scale) { return (int)strlen(s) * FONT_W * scale; }

#endif
