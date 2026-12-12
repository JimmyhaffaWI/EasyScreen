// host stand-ins for the AVR/ESP flash-read macros the TFT_eSPI font files use
#pragma once
#include <stdint.h>
#define PROGMEM
#define pgm_read_byte(a) (*(const uint8_t*)(a))
#define pgm_read_word(a) (*(const uint16_t*)(a))
#define pgm_read_dword(a) ((uintptr_t)*(const uintptr_t*)(a))
#define PGM_P const char*
