// SPDX-License-Identifier: GPL-3.0-or-later
#include <android/bitmap.h>
#include <jni.h>
#include <stdio.h>
#include <stdlib.h>

#include "page_encoder.h"
#include "protocol.h"

typedef struct {
    FILE *file;
    lbp2900_frame frame;
    const uint8_t *pixels;
    unsigned stride, width, height, paper, page, blocks;
} encoder_t;

static const int media[][2] = {{21000, 29700}, {21590, 27940}, {14800, 21000}, {10500, 14800}};

static int write_frame(encoder_t *encoder, enum lbp2900_message type, uint32_t page,
                       uint32_t block, const uint8_t *payload, size_t size)
{
    uint8_t header[LBP2900_HEADER_SIZE];
    encoder->frame.type = type;
    encoder->frame.page = page;
    encoder->frame.block = block;
    encoder->frame.size = (uint32_t)size;
    encoder->frame.payload_crc = lbp2900_crc32(payload, size);
    return !lbp2900_frame_write(header, &encoder->frame) ||
           fwrite(header, 1, sizeof(header), encoder->file) != sizeof(header) ||
           (size && fwrite(payload, 1, size, encoder->file) != size) ? -1 : 0;
}

JNIEXPORT jlong JNICALL Java_vn_io_vietphuong_lbp2900service_NativeEncoder_begin(
    JNIEnv *env, jclass klass, jstring path, jint paper, jlong high, jlong low)
{
    (void)klass;
    if (paper < 0 || paper >= (jint)(sizeof(media) / sizeof(media[0])))
        return 0;
    const char *name = (*env)->GetStringUTFChars(env, path, NULL);
    if (!name)
        return 0;
    FILE *file = fopen(name, "wb");
    (*env)->ReleaseStringUTFChars(env, path, name);
    if (!file)
        return 0;
    encoder_t *encoder = calloc(1, sizeof(*encoder));
    if (!encoder) {
        fclose(file);
        return 0;
    }
    encoder->file = file;
    encoder->paper = (unsigned)paper;
    for (unsigned i = 0; i < 8; i++) {
        unsigned shift = 56 - i * 8;
        encoder->frame.job_id[i] = (uint8_t)((uint64_t)high >> shift);
        encoder->frame.job_id[i + 8] = (uint8_t)((uint64_t)low >> shift);
    }
    uint8_t paper_id = (uint8_t)paper;
    if (write_frame(encoder, LBP2900_BEGIN_JOB, 0, 0, &paper_id, 1)) {
        fclose(file);
        free(encoder);
        return 0;
    }
    return (jlong)(intptr_t)encoder;
}

static int read_row(void *ctx, int y, uint8_t *rgb, size_t size)
{
    const encoder_t *encoder = ctx;
    const uint8_t *rgba = encoder->pixels + (size_t)y * encoder->stride;
    if ((unsigned)y >= encoder->height || size != (size_t)encoder->width * 3)
        return -1;
    for (unsigned x = 0; x < encoder->width; x++) {
        *rgb++ = *rgba++;
        *rgb++ = *rgba++;
        *rgb++ = *rgba++;
        rgba++;
    }
    return 0;
}

static int write_band(void *ctx, unsigned index, const uint8_t *data, size_t size)
{
    encoder_t *encoder = ctx;
    encoder->blocks++;
    return write_frame(encoder, LBP2900_BAND, encoder->page, index, data, size);
}

JNIEXPORT jint JNICALL Java_vn_io_vietphuong_lbp2900service_NativeEncoder_page(
    JNIEnv *env, jclass klass, jlong handle, jobject bitmap)
{
    (void)klass;
    encoder_t *encoder = (encoder_t *)(intptr_t)handle;
    AndroidBitmapInfo info;
    void *pixels;
    if (!encoder || AndroidBitmap_getInfo(env, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS ||
        info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 ||
        info.width != (unsigned)media[encoder->paper][0] * 300 / 2540 ||
        info.height != (unsigned)media[encoder->paper][1] * 300 / 2540 ||
        AndroidBitmap_lockPixels(env, bitmap, &pixels) != ANDROID_BITMAP_RESULT_SUCCESS)
        return -1;
    encoder->pixels = pixels;
    encoder->width = info.width;
    encoder->height = info.height;
    encoder->stride = info.stride;
    encoder->page++;
    encoder->blocks = 0;
    int result = write_frame(encoder, LBP2900_BEGIN_PAGE, encoder->page, 0, NULL, 0);
    if (!result)
        result = lbp2900_encode_page(media[encoder->paper][0], media[encoder->paper][1],
                                    300, 3, read_row, write_band, encoder);
    AndroidBitmap_unlockPixels(env, bitmap);
    encoder->pixels = NULL;
    return result ? result : write_frame(encoder, LBP2900_END_PAGE, encoder->page,
                                         encoder->blocks, NULL, 0);
}

JNIEXPORT jint JNICALL Java_vn_io_vietphuong_lbp2900service_NativeEncoder_end(
    JNIEnv *env, jclass klass, jlong handle, jboolean complete)
{
    (void)env;
    (void)klass;
    encoder_t *encoder = (encoder_t *)(intptr_t)handle;
    if (!encoder)
        return -1;
    int result = complete ? write_frame(encoder, LBP2900_END_JOB, encoder->page, 0, NULL, 0) : 0;
    if (fclose(encoder->file))
        result = -1;
    free(encoder);
    return result;
}
