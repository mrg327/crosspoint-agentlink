// Host stub for test/nimble_bond_store: the NVS calls the store makes (bond_store_check.c has them).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef int esp_err_t;
typedef uint32_t nvs_handle_t;
#define ESP_OK 0
#define ESP_ERR_NVS_NOT_FOUND 0x1102
typedef enum { NVS_READONLY, NVS_READWRITE } nvs_open_mode_t;
esp_err_t nvs_open(const char* ns, nvs_open_mode_t m, nvs_handle_t* h);
void nvs_close(nvs_handle_t h);
esp_err_t nvs_get_blob(nvs_handle_t h, const char* k, void* v, size_t* len);
esp_err_t nvs_set_blob(nvs_handle_t h, const char* k, const void* v, size_t len);
esp_err_t nvs_erase_key(nvs_handle_t h, const char* k);
esp_err_t nvs_commit(nvs_handle_t h);
