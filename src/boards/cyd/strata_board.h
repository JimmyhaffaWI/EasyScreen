// Strata's own OTA identity; use the unchanged CYD electrical and Wi-Fi settings.
// Force-included by only the Strata CYD environments.
#pragma once
#define BOARD_NO_LOGOS 1
#include "board.h"
#undef BOARD_NAME
#undef BOARD_TITLE
#define BOARD_NAME "cyd_strata"
#define BOARD_TITLE "CYD 2.8-inch (ESP32-2432S028R), Strata theme"
