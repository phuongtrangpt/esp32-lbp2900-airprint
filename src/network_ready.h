#pragma once

#include "ethernet.h"
#include "wifi.h"

static inline bool network_ready(void)
{
    char ip[16];
    return wifi_connected() || ethernet_get_ip(ip, sizeof(ip));
}
