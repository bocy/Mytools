#include "icon_win.h"
#include "icon_raster.h"

#include <stdlib.h>
#include <string.h>

/* 32-bit icons created with CreateIconIndirect need a V5 header, premultiplied
   color, and an all-zero AND mask. The .ico on disk stays straight alpha; that
   is a different path (the shell reads the resource itself). */
HICON icon_make(int size) {
    BITMAPV5HEADER bi;
    ICONINFO info;
    HDC screen;
    HBITMAP color = NULL;
    HBITMAP mask = NULL;
    HICON icon = NULL;
    void *bits = NULL;
    unsigned char *rgba;
    unsigned char *mask_bits;
    int mask_stride;
    int y, x;
    unsigned char *dst;

    if (size < 1) size = 1;
    if (size > 256) size = 256;
    rgba = (unsigned char *)malloc((size_t)size * (size_t)size * 4);
    if (!rgba) return NULL;
    icon_render_rgba(rgba, size);

    memset(&bi, 0, sizeof bi);
    bi.bV5Size = sizeof bi;
    bi.bV5Width = size;
    bi.bV5Height = size;
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;
    bi.bV5CSType = 0x57696E20; /* LCS_WINDOWS_COLOR_SPACE */

    screen = GetDC(NULL);
    color = CreateDIBSection(screen, (BITMAPINFO *)&bi, DIB_RGB_COLORS, &bits, NULL, 0);
    ReleaseDC(NULL, screen);
    if (!color || !bits) {
        free(rgba);
        if (color) DeleteObject(color);
        return NULL;
    }

    dst = (unsigned char *)bits;
    for (y = size - 1; y >= 0; y--) {
        const unsigned char *src = rgba + (size_t)y * (size_t)size * 4;
        for (x = 0; x < size; x++) {
            unsigned int r = src[0], g = src[1], b = src[2], a = src[3];
            dst[0] = (unsigned char)((b * a + 127) / 255);
            dst[1] = (unsigned char)((g * a + 127) / 255);
            dst[2] = (unsigned char)((r * a + 127) / 255);
            dst[3] = (unsigned char)a;
            src += 4;
            dst += 4;
        }
    }
    free(rgba);

    mask_stride = ((size + 31) / 32) * 4;
    mask_bits = (unsigned char *)calloc((size_t)mask_stride * (size_t)size, 1);
    if (!mask_bits) {
        DeleteObject(color);
        return NULL;
    }
    mask = CreateBitmap(size, size, 1, 1, mask_bits);
    free(mask_bits);
    if (!mask) {
        DeleteObject(color);
        return NULL;
    }

    memset(&info, 0, sizeof info);
    info.fIcon = TRUE;
    info.hbmColor = color;
    info.hbmMask = mask;
    icon = CreateIconIndirect(&info);
    DeleteObject(color);
    DeleteObject(mask);
    return icon;
}
