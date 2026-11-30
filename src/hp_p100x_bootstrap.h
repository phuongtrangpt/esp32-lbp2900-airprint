#pragma once

#include <stdint.h>

typedef enum {
    HP_BOOTSTRAP_UNSUPPORTED,
    HP_BOOTSTRAP_P1005,
    HP_BOOTSTRAP_P1006,
} hp_p100x_bootstrap_t;

// OpenPrinting hplj1000 aliases P1007 to P1005 and P1008 to P1006.
static inline hp_p100x_bootstrap_t hp_p100x_bootstrap_for(uint16_t vid, uint16_t pid)
{
    if (vid != 0x03f0)
        return HP_BOOTSTRAP_UNSUPPORTED;
    switch (pid) {
    case 0x3d17:
    case 0x4817:
        return HP_BOOTSTRAP_P1005;
    case 0x3e17:
    case 0x4917:
        return HP_BOOTSTRAP_P1006;
    default:
        return HP_BOOTSTRAP_UNSUPPORTED;
    }
}
