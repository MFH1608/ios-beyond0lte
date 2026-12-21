/* SPDX-License-Identifier: BSD-2-Clause
 * Compile-time board profile for the shared Exynos 9820 XNU kernel.
 *
 * This fork defaults to beyond0lte (Galaxy S10e, SM-G970F). Build for the S10
 * or S10+ with -DB2L_BOARD_BEYOND1LTE / -DB2L_BOARD_BEYOND2LTE (or change the
 * default below). Only the board identity string and the panel/brightness
 * profile change: CPU, GIC, UFS, touch, WiFi, USB and memory code are shared.
 *
 * Panel facts, LineageOS android_kernel_samsung_exynos9820 (GPL, facts only):
 *  - beyond0: s6e3fa7_beyond0_a3_s0, 1080x2280, DSC off, vtotal 2304,
 *    normal AOR table 0x0014..0x08D4, index 31 = 0x04B2.
 *  - beyond1: s6e3ha9_beyond1_a3_s0, 1440x3040, DSC on, vtotal 3064,
 *    normal AOR table 0x0014..0x0BC9, index 31 = 0x0601.
 */
#ifndef B2L_BOARD_CONFIG_H
#define B2L_BOARD_CONFIG_H

/* scripts/build-kernel.sh writes b2l_build_board.h next to this file in the
 * disposable XNU tree from B2L_BOARD (scripts/b2l_board.py). The committed
 * source defaults to beyond0lte when the generated header is absent. */
#if defined(__has_include)
# if __has_include("b2l_build_board.h")
#  include "b2l_build_board.h"
# endif
#endif

#if !defined(B2L_BOARD_BEYOND0LTE) && !defined(B2L_BOARD_BEYOND1LTE) && \
    !defined(B2L_BOARD_BEYOND2LTE)
#define B2L_BOARD_BEYOND0LTE 1
#endif

#if defined(B2L_BOARD_BEYOND0LTE)
#define B2L_BOARD_NAME        "beyond0lte"
#define B2L_BOARD_DT_COMPAT   "samsung,beyond0lte"
#define B2L_BOARD_MODEL       "SM-G970F"
#define B2L_BATTERY_MAH       3100u
#define B2L_PANEL_S6E3FA7     1
#define B2L_PANEL_VTOTAL      2304u
#define B2L_AOR_MIN           0x0014u
#define B2L_AOR_MAX           0x08D4u
#define B2L_AOR_MEDIUM        0x04B2u
#elif defined(B2L_BOARD_BEYOND1LTE)
#define B2L_BOARD_NAME        "beyond1lte"
#define B2L_BOARD_DT_COMPAT   "samsung,beyond1lte"
#define B2L_BOARD_MODEL       "SM-G973F"
#define B2L_BATTERY_MAH       3400u
#define B2L_PANEL_S6E3HA9     1
#define B2L_PANEL_VTOTAL      3064u
#define B2L_AOR_MIN           0x0014u
#define B2L_AOR_MAX           0x0BC9u
#define B2L_AOR_MEDIUM        0x0601u
#elif defined(B2L_BOARD_BEYOND2LTE)
#define B2L_BOARD_NAME        "beyond2lte"
#define B2L_BOARD_DT_COMPAT   "samsung,beyond2lte"
#define B2L_BOARD_MODEL       "SM-G975F"
#define B2L_BATTERY_MAH       4100u
#define B2L_PANEL_S6E3HA9     1
#define B2L_PANEL_VTOTAL      3064u
#define B2L_AOR_MIN           0x0014u
#define B2L_AOR_MAX           0x0BC9u
#define B2L_AOR_MEDIUM        0x0601u
#endif

#endif