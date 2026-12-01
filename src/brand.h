#pragma once
#include "local_config.h"
#define VP_BRAND "vietphuong esp"
#define VP_FACEBOOK "https://www.facebook.com/leviethoaiphuong"
#define VP_AP_PREFIX "vietphuong esp"
// Temporary setup hotspot only; this shared default is not administrator
// authentication.
#define VP_SETUP_IP "192.168.4.1"
#if defined(PRINTSERVER_HP_PC_OFFLOAD)
// Print Connect releases are hosted here; an old build variable must not
// silently redirect this dedicated profile back to retired GitHub Pages.
#define VP_CLOUD_BASE "https://esp.vietphuong.io.vn/"
#else
#define VP_CLOUD_BASE FIRMWARE_UPDATE_BASE_URL
#endif
#if defined(PRINTSERVER_HP_PC_LAN)
#define VP_PROFILE "hp_pc_lan"
#elif defined(PRINTSERVER_HP_PC_OFFLOAD)
#define VP_PROFILE "hp_pc"
#elif defined(PRINTSERVER_PROFILE_HP_P1008)
#define VP_PROFILE "hp_p1008"
#elif defined(PRINTSERVER_PROFILE_HP)
#define VP_PROFILE "hp"
#elif defined(PRINTSERVER_PROFILE_CANON)
#define VP_PROFILE "canon"
#elif defined(PRINTSERVER_PROFILE_PIXMA)
#define VP_PROFILE "pixma"
#elif defined(PRINTSERVER_PROFILE_STANDARD)
#define VP_PROFILE "standard"
#else
#define VP_PROFILE "all"
#endif
