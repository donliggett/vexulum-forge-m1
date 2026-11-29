/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Draws pack pictures into a 128x64 1-bit frame. The frame uses the XBM layout
   (16 bytes per row, bit 0 = leftmost pixel, 1 = ink), so the app can show it with
   u8g2_DrawXBMP. Text and UI are drawn by the app on top. */
#ifndef FORGE_DRAW_H
#define FORGE_DRAW_H

#include <stdint.h>
#include "forge_pack.h"

#define FORGE_SCREEN_W 128
#define FORGE_SCREEN_H 64
#define FORGE_FRAME_BYTES (FORGE_SCREEN_W / 8 * FORGE_SCREEN_H)

void forge_frame_fill(uint8_t *frame, int ink);
int forge_frame_get(const uint8_t *frame, int x, int y);
void forge_frame_set(uint8_t *frame, int x, int y, int ink);

/* Draws a scene asset with an ordered dither: columns src_x.. of the picture go to
   columns dst_x .. dst_x + w - 1 of the frame. light is in percent (100 = as drawn). */
void forge_draw_scene(uint8_t *frame, const forge_asset *scene, int src_x, int dst_x, int w, int light);

/* Draws a figure asset with its top-left corner at (x, y): clears its halo to
   paper, then sets its ink. Clipped to the frame. */
void forge_draw_figure(uint8_t *frame, const forge_asset *figure, int x, int y);

#endif /* FORGE_DRAW_H */
