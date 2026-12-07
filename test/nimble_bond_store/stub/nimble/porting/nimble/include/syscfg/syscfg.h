// Host stub for test/nimble_bond_store: the store's build options. Three bonds, no host privacy.
#pragma once
#define MYNEWT_VAL(x) MYNEWT_VAL_##x
#define MYNEWT_VAL_BLE_STORE_CONFIG_PERSIST 1
#define MYNEWT_VAL_BLE_STORE_MAX_BONDS 3
#define MYNEWT_VAL_BLE_STORE_MAX_CCCDS 8
#define MYNEWT_VAL_BLE_STORE_MAX_CSFCS 3
#define MYNEWT_VAL_BLE_STORE_MAX_EADS 3
#define MYNEWT_VAL_BLE_GATT_CSFC_SIZE 1
#define MYNEWT_VAL_ENC_ADV_DATA 0
#define MYNEWT_VAL_BLE_HOST_BASED_PRIVACY 0
