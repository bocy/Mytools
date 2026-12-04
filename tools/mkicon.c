/* Write src/app.ico from the same vector rasterizer the app uses at runtime. */

#include "../src/icon_raster.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int k_sizes[] = {
    16, 20, 24, 28, 30, 32, 36, 40, 42, 48, 60, 64, 72, 80, 96, 128, 256
};

static void put_u16(unsigned char *p, unsigned v) {
    p[0] = (unsigned char)(v & 255);
    p[1] = (unsigned char)((v >> 8) & 255);
}

static void put_u32(unsigned char *p, unsigned v) {
    p[0] = (unsigned char)(v & 255);
    p[1] = (unsigned char)((v >> 8) & 255);
    p[2] = (unsigned char)((v >> 16) & 255);
    p[3] = (unsigned char)((v >> 24) & 255);
}

/* 32-bit BMP icon image: straight alpha, plus an AND mask. */
static unsigned char *dib_image(const unsigned char *rgba, int size, size_t *out_len) {
    int mask_stride = ((size + 31) / 32) * 4;
    size_t xor_bytes = (size_t)size * (size_t)size * 4;
    size_t mask_bytes = (size_t)mask_stride * (size_t)size;
    size_t total = 40 + xor_bytes + mask_bytes;
    unsigned char *buf = (unsigned char *)calloc(1, total);
    unsigned char *xor_base;
    unsigned char *mask;
    int y, x;

    if (!buf) return NULL;
    put_u32(buf + 0, 40);
    put_u32(buf + 4, (unsigned)size);
    put_u32(buf + 8, (unsigned)(size * 2));
    put_u16(buf + 12, 1);
    put_u16(buf + 14, 32);
    put_u32(buf + 20, (unsigned)(xor_bytes + mask_bytes));
    xor_base = buf + 40;
    for (y = 0; y < size; y++) {
        unsigned char *row = xor_base + (size_t)(size - 1 - y) * (size_t)size * 4;
        const unsigned char *src = rgba + (size_t)y * (size_t)size * 4;
        for (x = 0; x < size; x++) {
            row[x * 4 + 0] = src[x * 4 + 2];
            row[x * 4 + 1] = src[x * 4 + 1];
            row[x * 4 + 2] = src[x * 4 + 0];
            row[x * 4 + 3] = src[x * 4 + 3];
        }
    }
    mask = xor_base + xor_bytes;
    for (y = 0; y < size; y++) {
        unsigned char *row = mask + (size_t)(size - 1 - y) * (size_t)mask_stride;
        const unsigned char *src = rgba + (size_t)y * (size_t)size * 4;
        for (x = 0; x < size; x++) {
            if (src[x * 4 + 3] < 128) row[x / 8] |= (unsigned char)(0x80 >> (x % 8));
        }
    }
    *out_len = total;
    return buf;
}

static int looks_like_mark(const unsigned char *rgba, int size) {
    const unsigned char *c = rgba + ((size_t)(size / 2) * (size_t)size + (size_t)(size / 2)) * 4;
    const unsigned char *corner = rgba;
    int whites = 0;
    int i, n = size * size;
    if (c[3] < 200) return 0;
    if (c[0] > 180) return 0; /* center is the teal gap, not a brace */
    if (corner[3] > 40) return 0;
    for (i = 0; i < n; i++) {
        const unsigned char *p = rgba + (size_t)i * 4;
        if (p[3] > 200 && p[0] > 230 && p[1] > 230 && p[2] > 230) whites++;
    }
    return whites > size;
}

int main(int argc, char **argv) {
    const char *path = argc > 1 ? argv[1] : "src/app.ico";
    int count = (int)(sizeof k_sizes / sizeof k_sizes[0]);
    unsigned char *blobs[32];
    size_t lens[32];
    size_t total;
    unsigned char *file;
    unsigned char *cursor;
    FILE *fp;
    int i;
    unsigned offset;

    if (count > 32) return 1;
    memset(blobs, 0, sizeof blobs);
    total = (size_t)(6 + 16 * count);
    for (i = 0; i < count; i++) {
        int size = k_sizes[i];
        unsigned char *rgba = (unsigned char *)malloc((size_t)size * (size_t)size * 4);
        if (!rgba) return 1;
        icon_render_rgba(rgba, size);
        if (size == 32 && !looks_like_mark(rgba, size)) {
            fprintf(stderr, "icon rasterizer failed the 32px sanity check\n");
            free(rgba);
            return 1;
        }
        blobs[i] = dib_image(rgba, size, &lens[i]);
        free(rgba);
        if (!blobs[i]) return 1;
        total += lens[i];
    }

    file = (unsigned char *)malloc(total);
    if (!file) return 1;
    put_u16(file + 0, 0);
    put_u16(file + 2, 1);
    put_u16(file + 4, (unsigned)count);
    offset = (unsigned)(6 + 16 * count);
    for (i = 0; i < count; i++) {
        unsigned char *e = file + 6 + 16 * i;
        int size = k_sizes[i];
        e[0] = (unsigned char)(size >= 256 ? 0 : size);
        e[1] = (unsigned char)(size >= 256 ? 0 : size);
        e[2] = 0;
        e[3] = 0;
        put_u16(e + 4, 1);
        put_u16(e + 6, 32);
        put_u32(e + 8, (unsigned)lens[i]);
        put_u32(e + 12, offset);
        offset += (unsigned)lens[i];
    }
    cursor = file + 6 + 16 * count;
    for (i = 0; i < count; i++) {
        memcpy(cursor, blobs[i], lens[i]);
        cursor += lens[i];
        free(blobs[i]);
    }
    fp = fopen(path, "wb");
    if (!fp) {
        perror(path);
        free(file);
        return 1;
    }
    if (fwrite(file, 1, total, fp) != total) {
        fclose(fp);
        free(file);
        return 1;
    }
    fclose(fp);
    free(file);
    printf("wrote %s (%d sizes)\n", path, count);
    return 0;
}
