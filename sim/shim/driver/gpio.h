#pragma once
#include <cstdint>
typedef int gpio_num_t;
enum : int { GPIO_NUM_NC = -1 };
#define GPIO_IS_VALID_GPIO(p) ((p) >= 0 && (p) < 49)
typedef int esp_err_t;
#ifndef ESP_OK
#define ESP_OK 0
#define ESP_FAIL -1
#endif
typedef enum { GPIO_MODE_DISABLE = 0, GPIO_MODE_INPUT = 1, GPIO_MODE_OUTPUT = 2, GPIO_MODE_INPUT_OUTPUT = 3 } gpio_mode_t;
typedef enum { GPIO_PULLUP_ONLY, GPIO_PULLDOWN_ONLY, GPIO_PULLUP_PULLDOWN, GPIO_FLOATING } gpio_pull_mode_t;
typedef enum { GPIO_INTR_DISABLE, GPIO_INTR_POSEDGE, GPIO_INTR_NEGEDGE, GPIO_INTR_ANYEDGE, GPIO_INTR_LOW_LEVEL, GPIO_INTR_HIGH_LEVEL } gpio_int_type_t;
typedef enum { GPIO_DRIVE_CAP_0, GPIO_DRIVE_CAP_1, GPIO_DRIVE_CAP_2, GPIO_DRIVE_CAP_3 } gpio_drive_cap_t;
typedef struct {
  uint64_t pin_bit_mask;
  gpio_mode_t mode;
  int pull_up_en;
  int pull_down_en;
  gpio_int_type_t intr_type;
} gpio_config_t;
inline esp_err_t gpio_config(const gpio_config_t*) { return ESP_OK; }
inline esp_err_t gpio_hold_en(gpio_num_t) { return ESP_OK; }
inline esp_err_t gpio_hold_dis(gpio_num_t) { return ESP_OK; }
inline void gpio_deep_sleep_hold_en() {}
inline void gpio_deep_sleep_hold_dis() {}
inline esp_err_t gpio_set_level(gpio_num_t, uint32_t) { return ESP_OK; }
int sim_gpio_get_level(int pin);
inline int gpio_get_level(gpio_num_t p) { return sim_gpio_get_level(p); }
inline esp_err_t gpio_set_direction(gpio_num_t, gpio_mode_t) { return ESP_OK; }
inline esp_err_t gpio_set_pull_mode(gpio_num_t, gpio_pull_mode_t) { return ESP_OK; }
inline esp_err_t gpio_pullup_en(gpio_num_t) { return ESP_OK; }
inline esp_err_t gpio_pullup_dis(gpio_num_t) { return ESP_OK; }
inline esp_err_t gpio_pulldown_en(gpio_num_t) { return ESP_OK; }
inline esp_err_t gpio_pulldown_dis(gpio_num_t) { return ESP_OK; }
inline esp_err_t gpio_reset_pin(gpio_num_t) { return ESP_OK; }
inline esp_err_t gpio_wakeup_enable(gpio_num_t, gpio_int_type_t) { return ESP_OK; }
inline esp_err_t gpio_set_drive_capability(gpio_num_t, gpio_drive_cap_t) { return ESP_OK; }
inline esp_err_t gpio_set_intr_type(gpio_num_t, gpio_int_type_t) { return ESP_OK; }
