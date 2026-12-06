#pragma once
// Pulls in the user's settings (include/config.h, see include/config.example.h).
#if __has_include("config.h")
#include "config.h"
#else
#error "No include/config.h: copy include/config.example.h to include/config.h and fill it in."
#endif
