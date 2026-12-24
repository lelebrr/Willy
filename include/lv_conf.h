/**
 * @file lv_conf.h
 * Configuration file for LVGL v9.2 (migrated from v8.3)
 *
 * Only values that differ from LVGL's built-in defaults
 * (lv_conf_internal.h) are set here; everything else falls back to the
 * library defaults, which keeps this file small and forward-compatible.
 */

#ifndef LV_CONF_H
#define LV_CONF_H

#include <stdint.h>

/*====================
   COLOR SETTINGS
 *====================*/

#define LV_COLOR_DEPTH 16
/* NOTE (v9): LV_COLOR_16_SWAP no longer exists. The RGB565 byte swap is now
 * done per-flush in my_disp_flush() via lv_draw_sw_rgb565_swap(). */

/*=========================
   MEMORY SETTINGS
 *=========================*/

/* v9 uses the built-in TLSF allocator. The large LVGL draw buffers are still
 * allocated in PSRAM in initLVGL() (ps_malloc) and handed to
 * lv_display_set_buffers(); only LVGL's internal object pool lives here. */
#define LV_USE_STDLIB_MALLOC LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_STRING LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_BUILTIN
#define LV_MEM_SIZE (48U * 1024U)
#define LV_MEM_POOL_EXPAND_SIZE 0

/*====================
   HAL / TICK SETTINGS
 *====================*/

#define LV_DEF_REFR_PERIOD 30 /* msec */
/* NOTE (v9): LV_TICK_CUSTOM is gone. The tick source is set at runtime with
 * lv_tick_set_cb(millis) inside initLVGL(). */

/*=======================
 * FEATURE CONFIGURATION
 *=======================*/

#define LV_USE_SNAPSHOT 1

/*=====================
 *  FONTS
 *====================*/

#define LV_FONT_MONTSERRAT_12 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14

/*=====================
 *  THEMES
 *====================*/

#define LV_USE_THEME_DEFAULT 1
#define LV_THEME_DEFAULT_DARK 1
#define LV_THEME_DEFAULT_GROW 1
#define LV_THEME_DEFAULT_TRANSITION_TIME 80

#endif /*LV_CONF_H*/
