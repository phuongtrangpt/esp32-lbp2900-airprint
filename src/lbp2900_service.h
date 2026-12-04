// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdbool.h>

enum { LBP2900_SERVICE_PORT = 9163 };
bool lbp2900_service_start(void);
unsigned lbp2900_service_completed_pages(void);
