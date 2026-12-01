#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

#if defined(PRINTSERVER_HP_PC_LAN)
esp_err_t ethernet_start(const char *hostname);
bool ethernet_get_ip(char *buf, size_t size);
#else
static inline bool ethernet_get_ip(char *buf, size_t size)
{
    if (size)
        buf[0] = '\0';
    return false;
}
#endif
