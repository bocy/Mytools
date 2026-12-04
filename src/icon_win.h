#ifndef MYTOOLS_ICON_WIN_H
#define MYTOOLS_ICON_WIN_H

#include <windows.h>

/* Rasterize the vector mark at exactly `size` pixels and wrap it as an HICON. */
HICON icon_make(int size);

#endif
