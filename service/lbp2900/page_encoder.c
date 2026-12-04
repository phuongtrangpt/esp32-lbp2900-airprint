// SPDX-License-Identifier: GPL-3.0-or-later
#include "page_encoder.h"
#include "hiscoa-compress.h"
#include "mono_raster.h"

#include <stdlib.h>
#include <string.h>

int lbp2900_encode_page(int paper_width, int paper_height, int dpi, int bpp,
                       lbp2900_read_row read_row, lbp2900_write_band write_band, void *ctx)
{
    if ((dpi != 300 && dpi != 600) || (bpp != 1 && bpp != 3) ||
        paper_width <= LBP2900_MARGIN_LEFT + LBP2900_MARGIN_RIGHT || paper_width > 21590 ||
        paper_height <= LBP2900_MARGIN_TOP + LBP2900_MARGIN_BOTTOM || paper_height > 29700 ||
        !read_row || !write_band)
        return -1;

    const int scale = 600 / dpi;
    const int source_width = paper_width * dpi / 2540;
    const int source_height = paper_height * dpi / 2540;
    const size_t row_size = (size_t)source_width * bpp;
    const int left = LBP2900_MARGIN_LEFT * 600 / 2540;
    const int top = LBP2900_MARGIN_TOP * 600 / 2540;
    const int width = (paper_width - LBP2900_MARGIN_LEFT - LBP2900_MARGIN_RIGHT) * 600 / 2540;
    const int height = (paper_height - LBP2900_MARGIN_TOP - LBP2900_MARGIN_BOTTOM) * 600 / 2540;
    const size_t stride = (width + 7) / 8;
    const size_t band_size = stride * LBP2900_BAND_LINES;
    const size_t capacity = band_size * 2 + 64;
    uint8_t *pixels = malloc(row_size);
    uint8_t *mono = malloc(band_size);
    uint8_t *compressed = malloc(capacity);
    int result = -1;
    if (!pixels || !mono || !compressed)
        goto cleanup;

    int source_y = -1;
    int row_status = 1;
    for (int first = 0; first < height; first += LBP2900_BAND_LINES) {
        int rows = height - first;
        if (rows > LBP2900_BAND_LINES)
            rows = LBP2900_BAND_LINES;
        memset(mono, 0, stride * rows);
        for (int row = 0; row < rows; row++) {
            int output_y = top + first + row;
            int target_y = output_y / scale;
            while (source_y < target_y && source_y + 1 < source_height) {
                row_status = read_row(ctx, ++source_y, pixels, row_size);
                if (row_status < 0)
                    goto cleanup;
            }
            if (target_y == source_y && row_status == 0)
                mono_pack(mono + stride * row, width, pixels, source_width,
                          bpp, left, scale == 2, target_y * scale);
        }
        enum hiscoa_eob_type end = first + rows == height ? HISCOA_EOB_LAST : HISCOA_EOB_NORMAL;
        size_t size = hiscoa_compress_band(compressed, capacity, mono, stride, rows,
                                          end, &hiscoa_default_params);
        if (!size || size >= capacity || write_band(ctx, first / LBP2900_BAND_LINES, compressed, size))
            goto cleanup;
    }
    // Raster streams must consume the lower margin before starting another page.
    while (source_y + 1 < source_height) {
        if (read_row(ctx, ++source_y, pixels, row_size) < 0)
            goto cleanup;
    }
    result = 0;

cleanup:
    free(compressed);
    free(mono);
    free(pixels);
    return result;
}
