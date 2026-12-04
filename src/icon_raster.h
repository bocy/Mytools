#ifndef MYTOOLS_ICON_RASTER_H
#define MYTOOLS_ICON_RASTER_H

/* Straight-alpha RGBA, top-down, size*size*4 bytes. The same vector mark is
   used for the on-disk .ico and for icons created at runtime. */
void icon_render_rgba(unsigned char *rgba, int size);

#endif
