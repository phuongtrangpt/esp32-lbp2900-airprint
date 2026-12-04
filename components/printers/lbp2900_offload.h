// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "printer_driver.h"

// Each page must contain exactly the number of bands returned by page_begin.
// Any failure after opening a page requires aborting the session.
void *lbp2900_offload_begin(const printer_io_t *io, int paper);
int lbp2900_offload_page_begin(void *job);
int lbp2900_offload_band(void *job, unsigned index, const uint8_t *payload, size_t size);
int lbp2900_offload_page_end(void *job);
int lbp2900_offload_finish(void *job, bool aborting);
