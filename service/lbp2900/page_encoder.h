// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stddef.h>
#include <stdint.h>

enum {
    LBP2900_BAND_LINES = 70,
    LBP2900_MARGIN_LEFT = 500,
    LBP2900_MARGIN_RIGHT = 450,
    LBP2900_MARGIN_TOP = 400,
    LBP2900_MARGIN_BOTTOM = 400
};

// Read rows in order. Return 0 for pixels, 1 for a white row, or -1 on failure.
typedef int (*lbp2900_read_row)(void *ctx, int y, uint8_t *pixels, size_t size);
// The receiver must consume the band before returning. Return 0 to continue.
typedef int (*lbp2900_write_band)(void *ctx, unsigned index, const uint8_t *band, size_t size);

// Paper dimensions are hundredths of a millimeter; pixels are gray8 or RGB24.
int lbp2900_encode_page(int paper_width, int paper_height, int dpi, int bpp,
                       lbp2900_read_row read_row, lbp2900_write_band write_band, void *ctx);
