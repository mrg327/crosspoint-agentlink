#pragma once
// SNTP: the sim has no network, so time never syncs and SNTP never runs.
#include <sys/time.h>

typedef enum { SNTP_SYNC_STATUS_RESET, SNTP_SYNC_STATUS_COMPLETED, SNTP_SYNC_STATUS_IN_PROGRESS } sntp_sync_status_t;
typedef void (*sntp_sync_time_cb_t)(struct timeval* tv);
#define SNTP_OPMODE_POLL 0
#define ESP_SNTP_OPMODE_POLL 0
inline void sntp_set_time_sync_notification_cb(sntp_sync_time_cb_t) {}
inline sntp_sync_status_t sntp_get_sync_status() { return SNTP_SYNC_STATUS_RESET; }
inline bool esp_sntp_enabled() { return false; }
inline void esp_sntp_setoperatingmode(int) {}
inline void esp_sntp_setservername(int, const char*) {}
inline void esp_sntp_init() {}
inline void esp_sntp_stop() {}
inline void sntp_set_sync_interval(unsigned) {}
