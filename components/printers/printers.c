// The printer drivers built into the firmware. A new driver: add its
// declaration and its entry here, its source to CMakeLists.txt (and to
// host/Makefile for the host build). The firmware picks the one that matches
// the attached printer, else CONFIG_PRINTER_DRIVER.
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "printer_driver.h"

extern const printer_driver_t canon_lbp2900_driver, hp_p1006_driver, hp_p1008_driver;
extern const printer_driver_t generic_pcl5_driver, generic_postscript_driver;

extern const printer_driver_t canon_mg2500_driver, canon_mg2400_driver, canon_p200_driver, canon_mg2900_driver,
    canon_mg3000_driver, canon_e470_driver, canon_e460_driver, canon_ip2800_driver, canon_e3100_driver,
    canon_ts3100_driver, canon_mp230_driver, canon_ip2700_driver, canon_mp250_driver, canon_mp270_driver,
    canon_mp280_driver, canon_mp490_driver, canon_mp493_driver, canon_mp495_driver, canon_mx340_driver,
    canon_mx350_driver, canon_mx360_driver, canon_mx410_driver, canon_mx420_driver;

#if defined(PRINTSERVER_PROFILE_CAPT_FAMILY)
extern const printer_driver_t canon_lbp6000_driver, canon_lbp6200_driver,
    canon_lbp3010_driver, canon_lbp3100_driver, canon_lbp3300_driver, canon_lbp6300_driver;
#endif
const printer_driver_t *const printer_drivers[] = {
#if defined(PRINTSERVER_PROFILE_LBP6300)
    &canon_lbp6300_driver,
#elif defined(PRINTSERVER_PROFILE_LBP3300)
    &canon_lbp3300_driver,
#elif defined(PRINTSERVER_PROFILE_LBP6000)
    &canon_lbp6000_driver,
#elif defined(PRINTSERVER_PROFILE_LBP6200)
    &canon_lbp6200_driver,
#elif defined(PRINTSERVER_PROFILE_LBP3010)
    &canon_lbp3010_driver, &canon_lbp3100_driver,
#elif defined(PRINTSERVER_PROFILE_HP_P1008)
    &hp_p1008_driver,
#elif defined(PRINTSERVER_PROFILE_HP)
    &hp_p1006_driver,
#elif defined(PRINTSERVER_PROFILE_CANON)
    &canon_lbp2900_driver,
#elif defined(PRINTSERVER_PROFILE_PIXMA)
    &canon_mg2500_driver, &canon_mg2400_driver, &canon_p200_driver, &canon_mg2900_driver, &canon_mg3000_driver,
    &canon_e470_driver, &canon_e460_driver, &canon_ip2800_driver, &canon_e3100_driver, &canon_ts3100_driver,
    &canon_mp230_driver, &canon_ip2700_driver, &canon_mp250_driver, &canon_mp270_driver, &canon_mp280_driver,
    &canon_mp490_driver, &canon_mp493_driver, &canon_mp495_driver, &canon_mx340_driver, &canon_mx350_driver,
    &canon_mx360_driver, &canon_mx410_driver, &canon_mx420_driver,
#elif defined(PRINTSERVER_PROFILE_STANDARD)
    &generic_pcl5_driver, &generic_postscript_driver,
#else
    &canon_lbp2900_driver, &hp_p1006_driver, &canon_mg2500_driver, &canon_mg2400_driver, &canon_p200_driver, &canon_mg2900_driver, &canon_mg3000_driver,
    &canon_e470_driver, &canon_e460_driver, &canon_ip2800_driver, &canon_e3100_driver, &canon_ts3100_driver,
    &canon_mp230_driver, &canon_ip2700_driver, &canon_mp250_driver, &canon_mp270_driver, &canon_mp280_driver,
    &canon_mp490_driver, &canon_mp493_driver, &canon_mp495_driver, &canon_mx340_driver, &canon_mx350_driver,
    &canon_mx360_driver, &canon_mx410_driver, &canon_mx420_driver,
    &generic_pcl5_driver, &generic_postscript_driver,
#endif
    NULL,
};

const printer_driver_t *printer_driver_find(const char *id)
{
    for (int i = 0; printer_drivers[i]; i++)
        if (id && !strcmp(printer_drivers[i]->id, id))
            return printer_drivers[i];
    return NULL;
}

// The value of a Device ID key ("MDL" or its long form "MODEL") into out
static void device_id_field(const char *id, const char *key, const char *long_key, char *out, size_t n)
{
    out[0] = 0;
    for (const char *p = id; p && *p; p = strchr(p, ';') ? strchr(p, ';') + 1 : NULL) {
        while (*p == ' ')
            p++;
        size_t k = strlen(key), lk = strlen(long_key);
        const char *v = !strncmp(p, key, k) && p[k] == ':'            ? p + k + 1
                        : !strncmp(p, long_key, lk) && p[lk] == ':' ? p + lk + 1
                                                                      : NULL;
        if (!v)
            continue;
        size_t len = strcspn(v, ";");
        snprintf(out, n, "%.*s", (int)len, v);
        return;
    }
}

// Model names compared without case and without a trailing " series"
static bool same_model(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    if (la > 7 && !strcasecmp(a + la - 7, " series"))
        la -= 7;
    if (lb > 7 && !strcasecmp(b + lb - 7, " series"))
        lb -= 7;
    return la && la == lb && !strncasecmp(a, b, la);
}

const printer_driver_t *printer_driver_match(uint16_t vid, uint16_t pid, const char *device_id)
{
    for (int i = 0; printer_drivers[i]; i++)
        if (printer_drivers[i]->usb_vid && printer_drivers[i]->usb_vid == vid && printer_drivers[i]->usb_pid == pid)
            return printer_drivers[i];
#if defined(PRINTSERVER_PROFILE_CAPT_FAMILY)
    // Prototype profiles bind only to documented USB IDs, never a model string
    // or another printer advertising PCL/PS.
    return NULL;
#else
    char mfg[32], mdl[64];
    device_id_field(device_id, "MFG", "MANUFACTURER", mfg, sizeof(mfg));
    device_id_field(device_id, "MDL", "MODEL", mdl, sizeof(mdl));
    for (int i = 0; printer_drivers[i] && mdl[0]; i++) {
        const printer_driver_t *d = printer_drivers[i];
        if (d->usb_mdl && same_model(d->usb_mdl, mdl) && (!mfg[0] || !d->usb_mfg || !strcasecmp(d->usb_mfg, mfg)))
            return d;
    }
#if !defined(PRINTSERVER_PROFILE_HP) && !defined(PRINTSERVER_PROFILE_CANON) && !defined(PRINTSERVER_PROFILE_PIXMA)
    char commands[256];
    device_id_field(device_id,"CMD","COMMAND SET",commands,sizeof(commands));
    for (char *p=commands; p && *p;) {
        char *end=strchr(p,',');
        if (end) *end=0;
        while (*p==' ') p++;
        size_t n=strlen(p); while(n && p[n-1]==' ') p[--n]=0;
        if (!strcasecmp(p,"PCL") || !strcasecmp(p,"PCL5") || !strcasecmp(p,"PCL5E") || !strcasecmp(p,"PCL5C"))
            return &generic_pcl5_driver;
        if (!strcasecmp(p,"POSTSCRIPT") || !strcasecmp(p,"POSTSCRIPT2") || !strcasecmp(p,"POSTSCRIPT3") || !strcasecmp(p,"PS"))
            return &generic_postscript_driver;
        p=end?end+1:NULL;
    }
#endif
    return NULL;
#endif
}
