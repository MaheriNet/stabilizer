/* Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT */
/*
 * stabilizer-shot: capture the QNX Screen display to a PPM file (development/verification tool).
 *
 * Usage: stabilizer-shot [FILE]      (default /tmp/screen.ppm; needs a display-manager context, run as root)
 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <screen/screen.h>

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "/tmp/screen.ppm";
    screen_context_t ctx;
    screen_display_t disp, *displays = NULL;
    screen_pixmap_t pix;
    screen_buffer_t buf;
    int size[2], usage = SCREEN_USAGE_READ | SCREEN_USAGE_NATIVE, format = SCREEN_FORMAT_RGBX8888, ndisp = 0;

    if (screen_create_context(&ctx, SCREEN_DISPLAY_MANAGER_CONTEXT) != 0) {
        perror("screen_create_context(DISPLAY_MANAGER)");
        return 1;
    }
    /* SCREEN_PROPERTY_DISPLAYS fills one handle per display: query into an array, use the first */
    if (screen_get_context_property_iv(ctx, SCREEN_PROPERTY_DISPLAY_COUNT, &ndisp) != 0 || ndisp < 1 ||
        !(displays = calloc((size_t)ndisp, sizeof *displays)) ||
        screen_get_context_property_pv(ctx, SCREEN_PROPERTY_DISPLAYS, (void **)displays) != 0 ||
        screen_get_display_property_iv(displays[0], SCREEN_PROPERTY_SIZE, size) != 0) {
        perror("display query");
        return 1;
    }
    disp = displays[0];
    if (screen_create_pixmap(&pix, ctx) != 0 ||
        screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_USAGE, &usage) != 0 ||
        screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_FORMAT, &format) != 0 ||
        screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_BUFFER_SIZE, size) != 0 ||
        screen_create_pixmap_buffer(pix) != 0 ||
        screen_get_pixmap_property_pv(pix, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)&buf) != 0) {
        perror("pixmap setup");
        return 1;
    }
    if (screen_read_display(disp, buf, 0, NULL, 0) != 0) {
        perror("screen_read_display");
        return 1;
    }

    uint8_t *px;
    int stride;
    screen_get_buffer_property_pv(buf, SCREEN_PROPERTY_POINTER, (void **)&px);
    screen_get_buffer_property_iv(buf, SCREEN_PROPERTY_STRIDE, &stride);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return 1; }
    fprintf(f, "P6 %d %d 255\n", size[0], size[1]);
    for (int y = 0; y < size[1]; y++)
        for (int x = 0; x < size[0]; x++) {
            uint32_t v = *(uint32_t *)(px + y * stride + x * 4);
            uint8_t rgb[3] = { (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v };
            fwrite(rgb, 1, 3, f);
        }
    fclose(f);
    printf("%s: %dx%d\n", path, size[0], size[1]);

    free(displays);
    screen_destroy_pixmap(pix);
    screen_destroy_context(ctx);
    return 0;
}
