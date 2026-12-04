// SPDX-License-Identifier: GPL-3.0-or-later
#include "page_encoder.h"
#include "protocol.h"
#include "raster.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static const int media[][2] = {{21000, 29700}, {21590, 27940}, {14800, 21000}, {10500, 14800}};
typedef struct {
    lbp2900_frame frame;
    int paper, dpi, pages_done;
    FILE *page;
    size_t row_size;
    uint8_t row[21600];
} encoder_t;

static int read_file(void *ctx, uint8_t *buffer, size_t size)
{
    FILE *file = ctx;
    size_t count = fread(buffer, 1, size, file);
    return count ? (int)count : ferror(file) ? -1 : 0;
}

static int write_frame(encoder_t *encoder, enum lbp2900_message type,
                       uint32_t page, uint32_t block, const uint8_t *payload, size_t size)
{
    uint8_t header[LBP2900_HEADER_SIZE];
    encoder->frame.type = type;
    encoder->frame.page = page;
    encoder->frame.block = block;
    encoder->frame.size = (uint32_t)size;
    encoder->frame.payload_crc = lbp2900_crc32(payload, size);
    if (!lbp2900_frame_write(header, &encoder->frame) ||
        fwrite(header, 1, sizeof(header), stdout) != sizeof(header) ||
        (size && fwrite(payload, 1, size, stdout) != size))
        return RASTER_ERR_IO;
    return 0;
}

static bool matches(int pixels, int mm100, int dpi)
{
    int difference = pixels - mm100 * dpi / 2540;
    const int tolerance = (dpi * 5 + 253) / 254;
    return difference >= -tolerance && difference <= tolerance;
}

static int page_begin(void *ctx, const raster_page_t *page)
{
    encoder_t *encoder = ctx;
    if ((page->dpi != 300 && page->dpi != 600) ||
        (page->bytes_pp != 1 && page->bytes_pp != 3) ||
        encoder->pages_done + page->page > UINT16_MAX || page->width < 1 ||
        (size_t)page->width * page->bytes_pp > sizeof(encoder->row))
        return RASTER_ERR_UNSUPPORTED;
    unsigned paper = 0;
    while (paper < sizeof(media) / sizeof(media[0]) &&
           !(matches(page->width, media[paper][0], page->dpi) &&
             matches(page->height, media[paper][1], page->dpi)))
        paper++;
    if (paper == sizeof(media) / sizeof(media[0]))
        return RASTER_ERR_UNSUPPORTED;
    if (encoder->pages_done + page->page == 1) {
        encoder->paper = (int)paper;
        encoder->dpi = page->dpi;
    } else if ((int)paper != encoder->paper || page->dpi != encoder->dpi) {
        return RASTER_ERR_UNSUPPORTED;
    }

    encoder->row_size = (size_t)page->width * page->bytes_pp;
    encoder->page = tmpfile();
    return encoder->page ? 0 : RASTER_ERR_IO;
}

static int raster_line(void *ctx, int y, const uint8_t *pixels)
{
    (void)y;
    encoder_t *encoder = ctx;
    const size_t row_size = encoder->row_size;
    if (!pixels) {
        memset(encoder->row, 255, row_size);
        pixels = encoder->row;
    }
    return fwrite(pixels, 1, row_size, encoder->page) == row_size ? 0 : RASTER_ERR_IO;
}

typedef struct {
    encoder_t *encoder;
    const raster_page_t *page;
    unsigned bands;
    size_t source_stride;
} page_source_t;

static int page_row(void *ctx, int y, uint8_t *pixels, size_t size)
{
    page_source_t *source = ctx;
    if (y >= source->page->height)
        return 1;
    FILE *file = source->encoder->page;
    size_t copy = source->source_stride < size ? source->source_stride : size;
    memset(pixels, 255, size);
    if (fread(pixels, 1, copy, file) != copy ||
        (source->source_stride > copy && fseek(file, (long)(source->source_stride - copy), SEEK_CUR)))
        return -1;
    return 0;
}

static int output_band(void *ctx, unsigned index, const uint8_t *payload, size_t size)
{
    page_source_t *source = ctx;
    source->bands++;
    return write_frame(source->encoder, LBP2900_BAND, source->encoder->pages_done + source->page->page, index, payload, size);
}

static int page_end(void *ctx, const raster_page_t *page)
{
    encoder_t *encoder = ctx;
    page_source_t source = {
        .encoder = encoder, .page = page,
        .source_stride = (size_t)page->width * page->bytes_pp
    };
    const int *dimensions = media[encoder->paper];
    unsigned page_number = (unsigned)(encoder->pages_done + page->page);
    int result = fseek(encoder->page, 0, SEEK_SET);
    if (!result && page_number == 1) {
        uint8_t paper = (uint8_t)encoder->paper;
        result = write_frame(encoder, LBP2900_BEGIN_JOB, 0, 0, &paper, 1);
    }
    if (!result)
        result = write_frame(encoder, LBP2900_BEGIN_PAGE, page_number, 0, NULL, 0);
    if (!result)
        result = lbp2900_encode_page(dimensions[0], dimensions[1], page->dpi, page->bytes_pp,
                                    page_row, output_band, &source);
    fclose(encoder->page);
    encoder->page = NULL;
    if (!result)
        result = write_frame(encoder, LBP2900_END_PAGE, page_number, source.bands, NULL, 0);
    return result || fflush(stdout) == EOF ? RASTER_ERR_IO : 0;
}

static int hex_digit(char value)
{
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    return -1;
}

int main(int argc, char **argv)
{
    if ((argc != 2 && argc != 3) || strlen(argv[1]) != 32) {
        fprintf(stderr, "Usage: lbp2900-raster JOB_ID_HEX [COPIES] < input.raster > output.lbps\n");
        return 2;
    }
    long copies = 1;
    if (argc == 3) {
        char *end;
        copies = strtol(argv[2], &end, 10);
        if (*end || copies < 1 || copies > 99)
            return 2;
    }
    encoder_t encoder = {0};
    for (unsigned i = 0; i < 16; i++) {
        int high = hex_digit(argv[1][i * 2]), low = hex_digit(argv[1][i * 2 + 1]);
        if (high < 0 || low < 0)
            return 2;
        encoder.frame.job_id[i] = (uint8_t)((high << 4) | low);
    }
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) < 0 || _setmode(_fileno(stdout), _O_BINARY) < 0)
        return 2;
#endif
    const raster_cb_t callbacks = {.page_begin = page_begin, .line = raster_line, .page_end = page_end};
    int error = 0;
    for (long copy = 0; copy < copies; copy++) {
        if (copy && fseek(stdin, 0, SEEK_SET)) {
            error = RASTER_ERR_IO;
            break;
        }
        int pages = raster_decode(read_file, stdin, &callbacks, &encoder);
        if (pages <= 0) {
            error = pages ? pages : RASTER_ERR_FORMAT;
            break;
        }
        encoder.pages_done += pages;
    }
    if (encoder.page)
        fclose(encoder.page);
    if (error || write_frame(&encoder, LBP2900_END_JOB, (unsigned)encoder.pages_done, 0, NULL, 0) ||
        fflush(stdout) == EOF) {
        fprintf(stderr, "LBP2900 raster conversion failed (%d)\n", error);
        return 1;
    }
    return 0;
}
