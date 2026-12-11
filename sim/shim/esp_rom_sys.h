#pragma once
#include <cstdio>
#define esp_rom_printf(...) ((void)0)
void sim_delay_us(unsigned us);
inline void esp_rom_delay_us(unsigned us) { sim_delay_us(us); }
