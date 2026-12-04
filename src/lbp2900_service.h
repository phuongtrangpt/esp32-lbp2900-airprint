// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>
#include "printer_driver.h"

enum { LBP2900_SERVICE_PORT = 9163 };
bool lbp2900_service_start(void);
unsigned lbp2900_service_completed_pages(void);
int lbp2900_service_testpage(const printer_io_t *io);
