#ifndef SYMBOLS_H
#define SYMBOLS_H

/* The explorer's symbols (src/symbols.cpp, made by tools/make_symbols.py):
   ARGB, symbols[n][0] 16x16, symbols[n][1] 32x32. */

#include <exec/types.h>

enum {SYM_DRAWER, SYM_SHARED, SYM_PICTURE, SYM_PNG, SYM_IFF, SYM_JPG,
      SYM_GIF, SYM_BMP, SYM_TIF, SYM_WEBP, SYM_TGA, SYM_NUM};

extern const uint32 *const symbols[SYM_NUM][2];

#endif
