// SPDX-License-Identifier: GPL-3.0-or-later
#include "protocol.h"

#include <string.h>

static void put_u32(uint8_t *bytes, uint32_t value)
{
    for (unsigned i = 0; i < 4; i++)
        bytes[i] = (uint8_t)(value >> (24 - i * 8));
}

static uint32_t get_u32(const uint8_t *bytes)
{
    uint32_t value = 0;
    for (unsigned i = 0; i < 4; i++)
        value = (value << 8) | bytes[i];
    return value;
}

uint32_t lbp2900_crc32(const void *data, size_t size)
{
    const uint8_t *bytes = data;
    uint32_t crc = UINT32_MAX;
    while (size--) {
        crc ^= *bytes++;
        for (unsigned bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((0u - (crc & 1u)) & UINT32_C(0xedb88320));
    }
    return ~crc;
}

static bool valid(const lbp2900_frame *frame)
{
    const uint8_t empty_id[16] = {0};
    return frame->type >= LBP2900_BEGIN_JOB && frame->type <= LBP2900_ERROR &&
           frame->size <= LBP2900_MAX_PAYLOAD &&
           memcmp(frame->job_id, empty_id, sizeof(empty_id)) != 0;
}

bool lbp2900_frame_write(uint8_t header[LBP2900_HEADER_SIZE], const lbp2900_frame *frame)
{
    if (!valid(frame))
        return false;
    memcpy(header, "LBPS", 4);
    header[4] = LBP2900_PROTOCOL_VERSION;
    header[5] = (uint8_t)frame->type;
    header[6] = header[7] = 0;
    memcpy(header + 8, frame->job_id, sizeof(frame->job_id));
    put_u32(header + 24, frame->page);
    put_u32(header + 28, frame->block);
    put_u32(header + 32, frame->size);
    put_u32(header + 36, frame->payload_crc);
    return true;
}

bool lbp2900_frame_read(const uint8_t header[LBP2900_HEADER_SIZE], lbp2900_frame *frame)
{
    if (memcmp(header, "LBPS", 4) || header[4] != LBP2900_PROTOCOL_VERSION ||
        header[6] || header[7])
        return false;
    lbp2900_frame decoded = {
        .type = (enum lbp2900_message)header[5],
        .page = get_u32(header + 24),
        .block = get_u32(header + 28),
        .size = get_u32(header + 32),
        .payload_crc = get_u32(header + 36)
    };
    memcpy(decoded.job_id, header + 8, sizeof(decoded.job_id));
    if (!valid(&decoded))
        return false;
    *frame = decoded;
    return true;
}
