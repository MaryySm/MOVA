#pragma once

// Keep the pinned LILYGO configuration, with support for MOVA's generated fonts.
#include_next <lv_conf.h>
#undef LV_USE_FONT_COMPRESSED
#define LV_USE_FONT_COMPRESSED 1
