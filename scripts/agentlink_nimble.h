// AgentLink BLE builds (platformio.agentlink.ini): room for six bonds instead of three, so pairing a
// PC or two does not push the page turner's remote out of NimBLE's bond store (it drops the oldest
// when full). The bond store is NimBLE's host, compiled from source here, so the change takes
// effect; included on the command line after the prebuilt sdkconfig.h, like s3_nimble_psram.h.
#pragma once
#include <sdkconfig.h>

#undef CONFIG_BT_NIMBLE_MAX_BONDS
#define CONFIG_BT_NIMBLE_MAX_BONDS 6
