// Host check of NimBLE-Arduino's own bond store (store/config/src/ble_store_config.c and
// ble_store_nvs.c, compiled from the libdep) over an in-memory NVS that survives a "reboot", i.e. a
// re-init of the store's RAM from NVS. Built and run by test/test_patch_nimble_bond_store.py.
// Exit 0 when a re-pairing of a bonded peer (same address, new keys) is still there after a reboot,
// for our_sec and peer_sec, with the store not full and full (scripts/patch_nimble_bond_store.py).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nimble/nimble/host/include/host/ble_hs.h"
#include "nimble/nimble/host/store/config/include/store/config/ble_store_config.h"
#include "nvs.h"

struct ble_hs_cfg_t ble_hs_cfg;

#define CHECK(cond)                                            \
  do {                                                         \
    if (!(cond)) {                                             \
      printf("%s:%d: %s failed\n", __FILE__, __LINE__, #cond); \
      exit(2);                                                 \
    }                                                          \
  } while (0)

// In-memory NVS, namespace "nimble_bond" only.
#define SLOTS 64
static struct {
  char key[16];
  unsigned char val[256];
  size_t len;
  int used;
} nvs[SLOTS];

static int nvsFind(const char* key) {
  for (int i = 0; i < SLOTS; i++) {
    if (nvs[i].used && strcmp(nvs[i].key, key) == 0) return i;
  }
  return -1;
}

esp_err_t nvs_open(const char* ns, nvs_open_mode_t mode, nvs_handle_t* handle) {
  (void)mode;
  CHECK(strcmp(ns, "nimble_bond") == 0);
  *handle = 1;
  return ESP_OK;
}
void nvs_close(nvs_handle_t handle) { (void)handle; }
esp_err_t nvs_commit(nvs_handle_t handle) {
  (void)handle;
  return ESP_OK;
}
esp_err_t nvs_get_blob(nvs_handle_t handle, const char* key, void* val, size_t* len) {
  (void)handle;
  const int i = nvsFind(key);
  if (i < 0) return ESP_ERR_NVS_NOT_FOUND;
  if (val) memcpy(val, nvs[i].val, nvs[i].len);
  *len = nvs[i].len;
  return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t handle, const char* key, const void* val, size_t len) {
  (void)handle;
  int i = nvsFind(key);
  for (int j = 0; i < 0 && j < SLOTS; j++) {
    if (!nvs[j].used) i = j;
  }
  CHECK(i >= 0 && len <= sizeof nvs[i].val && strlen(key) < sizeof nvs[i].key);
  nvs[i].used = 1;
  strcpy(nvs[i].key, key);
  memcpy(nvs[i].val, val, len);
  nvs[i].len = len;
  return ESP_OK;
}
esp_err_t nvs_erase_key(nvs_handle_t handle, const char* key) {
  (void)handle;
  const int i = nvsFind(key);
  if (i < 0) return ESP_ERR_NVS_NOT_FOUND;
  nvs[i].used = 0;
  return ESP_OK;
}

// From NimBLE's ble_store.c, which is not compiled here.
void ble_store_key_from_value_sec(struct ble_store_key_sec* out, const struct ble_store_value_sec* v) {
  out->peer_addr = v->peer_addr;
  out->idx = 0;
}
void ble_store_key_from_value_cccd(struct ble_store_key_cccd* out, const struct ble_store_value_cccd* v) {
  out->peer_addr = v->peer_addr;
  out->chr_val_handle = v->chr_val_handle;
  out->idx = 0;
}
void ble_store_key_from_value_csfc(struct ble_store_key_csfc* out, const struct ble_store_value_csfc* v) {
  out->peer_addr = v->peer_addr;
  out->idx = 0;
}
void ble_store_key_from_value_rpa_rec(struct ble_store_key_rpa_rec* out, const struct ble_store_value_rpa_rec* v) {
  out->peer_rpa_addr = v->peer_rpa_addr;
  out->idx = 0;
}
void ble_store_key_from_value_local_irk(struct ble_store_key_local_irk* out,
                                        const struct ble_store_value_local_irk* v) {
  out->addr = v->addr;
  out->idx = 0;
}

static const int kTypes[2] = {BLE_STORE_OBJ_TYPE_OUR_SEC, BLE_STORE_OBJ_TYPE_PEER_SEC};
static const char* const kNames[2] = {"our_sec", "peer_sec"};
static int failures = 0;

// RAM lists cleared and reloaded from NVS, as at boot.
static void reboot(void) { ble_store_config_init(); }

// A bond with peer address peer:peer:...; ltk is all bytes `ltk`.
static int writeBond(int type, int peer, int ltk) {
  union ble_store_value v;
  memset(&v, 0, sizeof v);
  memset(v.sec.peer_addr.val, peer, sizeof v.sec.peer_addr.val);
  v.sec.key_size = 16;
  v.sec.ltk_present = 1;
  memset(v.sec.ltk, ltk, sizeof v.sec.ltk);
  v.sec.authenticated = 1;
  v.sec.sc = 1;
  return ble_hs_cfg.store_write_cb(type, &v);
}

static int readLtk(int type, int peer) {
  union ble_store_key k;
  union ble_store_value v;
  memset(&k, 0, sizeof k);
  memset(k.sec.peer_addr.val, peer, sizeof k.sec.peer_addr.val);
  if (ble_hs_cfg.store_read_cb(type, &k, &v) != 0) return -1;
  return v.sec.ltk[0];
}

static void expect(const char* step, int type, int peer, int want) {
  const int got = readLtk(kTypes[type], peer);
  printf("%-8s %-22s peer %X ltk %d (want %d)%s\n", kNames[type], step, peer, got, want, got == want ? "" : " FAIL");
  failures += got != want;
}

int main(void) {
  reboot();
  for (int t = 0; t < 2; t++) {
    CHECK(writeBond(kTypes[t], 0xA, 1) == 0);
    CHECK(writeBond(kTypes[t], 0xB, 1) == 0);
    CHECK(writeBond(kTypes[t], 0xA, 2) == 0);  // re-pair A: same address, new keys
  }
  reboot();
  for (int t = 0; t < 2; t++) {
    expect("re-pair, reboot", t, 0xA, 2);
    expect("re-pair, reboot", t, 0xB, 1);
  }

  // The store is full (three bonds here): a re-pair must neither fail nor push another bond out.
  for (int t = 0; t < 2; t++) {
    CHECK(writeBond(kTypes[t], 0xC, 1) == 0);
    CHECK(writeBond(kTypes[t], 0xB, 3) == 0);
  }
  reboot();
  for (int t = 0; t < 2; t++) {
    expect("full, re-pair, reboot", t, 0xA, 2);
    expect("full, re-pair, reboot", t, 0xB, 3);
    expect("full, re-pair, reboot", t, 0xC, 1);
  }

  printf(failures ? "FAIL\n" : "PASS\n");
  return failures ? 1 : 0;
}
