/* SPDX-License-Identifier: MPL-2.0 */
/* LVGL's configuration: only what differs from LVGL's own defaults
 * (lv_conf_internal.h fills in the rest). Software rendering into a 32-bit
 * buffer that src/display_gl.cpp shows through OpenGL ES 2; LVGL's built-in
 * Montserrat fonts. */
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_XRGB8888

/* The C library's allocator and printf; LVGL's own string functions (the
 * car's C library has no strnlen). */
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB

#define LV_USE_OS LV_OS_NONE
#define LV_DEF_REFR_PERIOD 16
#define LV_DPI_DEF 130

/* Rounded corners, arcs and anti-aliased lines. */
#define LV_DRAW_SW_COMPLEX 1
/* NEON blending in the car's build (Makefile: LVGL with -mfpu=neon), its
 * pixels left opaque (nbt_lvgl_neon.h); make vm-test checks the car's first
 * frame against the desktop's. */
#if defined(__ARM_NEON__) || defined(__ARM_NEON)
#define LV_USE_DRAW_SW_ASM LV_DRAW_SW_ASM_NEON
#define LV_DRAW_SW_NEON_CUSTOM_INCLUDE "nbt_lvgl_neon.h"
#else
#define LV_USE_DRAW_SW_ASM LV_DRAW_SW_ASM_NONE
#endif

/* LVGL's warnings reach the application's log (lv_log_register_print_cb). */
#define LV_USE_LOG 1
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
#define LV_LOG_PRINTF 0

/* Text: the built-in fonts in the sizes the screen uses. */
#define LV_FONT_MONTSERRAT_14 0
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_24 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_FMT_TXT_LARGE 1
#define LV_FONT_DEFAULT &lv_font_montserrat_20

/* Every object is styled by src/view.cpp, in NBT Manager's look: no theme. */
#define LV_USE_THEME_DEFAULT 0
#define LV_USE_THEME_SIMPLE 0
#define LV_USE_THEME_MONO 0

/* Nothing of LVGL's own demos and examples. */
#define LV_BUILD_EXAMPLES 0
#define LV_BUILD_DEMOS 0

#endif
