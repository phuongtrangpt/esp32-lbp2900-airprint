// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    LBP2900_PROTOCOL_VERSION = 1,
    LBP2900_HEADER_SIZE = 40,
    // Slightly above the largest compressed band buffer for supported paper.
    LBP2900_MAX_PAYLOAD = 87000
};

enum lbp2900_message {
    LBP2900_BEGIN_JOB = 1,
    LBP2900_BEGIN_PAGE,
    LBP2900_BAND,
    LBP2900_END_PAGE,
    LBP2900_END_JOB,
    LBP2900_CANCEL_JOB,
    LBP2900_ACK,
    LBP2900_ERROR
};

typedef struct {
    enum lbp2900_message type;
    uint8_t job_id[16];
    uint32_t page, block, size, payload_crc;
} lbp2900_frame;

bool lbp2900_frame_write(uint8_t header[LBP2900_HEADER_SIZE], const lbp2900_frame *frame);
bool lbp2900_frame_read(const uint8_t header[LBP2900_HEADER_SIZE], lbp2900_frame *frame);
uint32_t lbp2900_crc32(const void *data, size_t size);
