#pragma once

// Keep the pinned LILYGO configuration, with support for MOVA's generated fonts.
#ifdef MOVA_TWATCH_2020_V3
#include "TWatch2020LvglConfig.h"
#else
#include_next <lv_conf.h>
#endif
#undef LV_USE_FONT_COMPRESSED
#define LV_USE_FONT_COMPRESSED 1
