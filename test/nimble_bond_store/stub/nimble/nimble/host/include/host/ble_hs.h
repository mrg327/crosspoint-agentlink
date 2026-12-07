// Host stub for test/nimble_bond_store: what NimBLE's store sources take from ble_hs.h. The store
// types come from NimBLE's real ble_store.h (the libdep's include path is after this one).
#pragma once
#include <stdio.h>

#include "nimble/nimble/host/include/host/ble_store.h"

#define BLE_HS_ENOENT 5
#define BLE_HS_ENOTSUP 8
#define BLE_HS_EUNKNOWN 17
#define BLE_HS_ESTORE_CAP 27
#define BLE_HS_ESTORE_FAIL 28
#define BLE_HS_LOG(lvl, ...) ((void)0)
static inline void ble_hs_log_flat_buf(const void* buf, int len) {
  (void)buf;
  (void)len;
}

struct ble_hs_cfg_t {
  ble_store_read_fn* store_read_cb;
  ble_store_write_fn* store_write_cb;
  ble_store_delete_fn* store_delete_cb;
};
extern struct ble_hs_cfg_t ble_hs_cfg;
