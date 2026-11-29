/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "forge_draw.h"

static const uint8_t bayer8[8][8] = {
    {0, 32, 8, 40, 2, 34, 10, 42}, {48, 16, 56, 24, 50, 18, 58, 26},
    {12, 44, 4, 36, 14, 46, 6, 38}, {60, 28, 52, 20, 62, 30, 54, 22},
    {3, 35, 11, 43, 1, 33, 9, 41}, {51, 19, 59, 27, 49, 17, 57, 25},
    {15, 47, 7, 39, 13, 45, 5, 37}, {63, 31, 55, 23, 61, 29, 53, 21},
};

void forge_frame_fill(uint8_t *frame, int ink)
{
    int i;
    for (i = 0; i < FORGE_FRAME_BYTES; i++)
        frame[i] = ink ? 0xFF : 0x00;
}

int forge_frame_get(const uint8_t *frame, int x, int y)
{
    if (x < 0 || y < 0 || x >= FORGE_SCREEN_W || y >= FORGE_SCREEN_H)
        return 0;
    return (frame[y * (FORGE_SCREEN_W / 8) + x / 8] >> (x % 8)) & 1;
}

void forge_frame_set(uint8_t *frame, int x, int y, int ink)
{
    uint8_t *b;
    if (x < 0 || y < 0 || x >= FORGE_SCREEN_W || y >= FORGE_SCREEN_H)
        return;
    b = &frame[y * (FORGE_SCREEN_W / 8) + x / 8];
    if (ink)
        *b = (uint8_t)(*b | 1u << (x % 8));
    else
        *b = (uint8_t)(*b & ~(1u << (x % 8)));
}

void forge_draw_scene(uint8_t *frame, const forge_asset *scene, int src_x, int dst_x, int w, int light)
{
    int row = (scene->w + 3) / 4, x, y;
    for (y = 0; y < FORGE_SCREEN_H && y < scene->h; y++) {
        for (x = 0; x < w; x++) {
            int sx = src_x + x, level;
            long lit;
            if (sx < 0 || sx >= scene->w)
                continue;
            level = (scene->data[y * row + sx / 4] >> (2 * (sx % 4))) & 3;
            /* paper when level / 3 * light / 100 * 64 > bayer + 0.5, in integers; the
               pattern is anchored to the picture, so it moves with a pan */
            lit = (long)level * light * 128;
            forge_frame_set(frame, dst_x + x, y, !(lit > (2L * bayer8[y % 8][sx % 8] + 1) * 300));
        }
    }
}

void forge_draw_figure(uint8_t *frame, const forge_asset *figure, int x, int y)
{
    int row = (figure->w + 7) / 8, plane = row * figure->h, fx, fy;
    const uint8_t *ink = figure->data, *halo = figure->data + plane;
    for (fy = 0; fy < figure->h; fy++)
        for (fx = 0; fx < figure->w; fx++)
            if ((halo[fy * row + fx / 8] >> (fx % 8)) & 1)
                forge_frame_set(frame, x + fx, y + fy, 0);
    for (fy = 0; fy < figure->h; fy++)
        for (fx = 0; fx < figure->w; fx++)
            if ((ink[fy * row + fx / 8] >> (fx % 8)) & 1)
                forge_frame_set(frame, x + fx, y + fy, 1);
}
