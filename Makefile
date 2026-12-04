# Mytools：在 Linux 上交叉编译，或在 MSYS2 MinGW x64 里直接 make。

CC_WIN ?= x86_64-w64-mingw32-gcc
WINDRES ?= x86_64-w64-mingw32-windres
CC_HOST ?= gcc

SRC_LIB := src/json_format.c src/json_fold.c src/time_convert.c src/base64_util.c
SRC_UI := src/main.c src/icon_raster.c src/icon_win.c

CFLAGS_WIN := -std=c11 -O2 -s -Wall -Wextra -municode -mwindows \
	-DUNICODE -D_UNICODE -DWINVER=0x0601 -D_WIN32_WINNT=0x0601 \
	-ffunction-sections -fdata-sections
LDFLAGS_WIN := -static -static-libgcc -Wl,--gc-sections -lcomctl32 -lgdi32 -luser32 -lkernel32 -lm

.PHONY: all test win clean

all: test win

build dist:
	mkdir -p build dist

test: build $(SRC_LIB) tests/test_tools.c
	$(CC_HOST) -std=c11 -Wall -Wextra -Werror -O2 -o build/tests tests/test_tools.c $(SRC_LIB)
	./build/tests

src/app.ico: tools/mkicon.c src/icon_raster.c src/icon_raster.h | build
	$(CC_HOST) -std=c11 -Wall -Wextra -Werror -O2 -o build/mkicon tools/mkicon.c src/icon_raster.c -lm
	./build/mkicon $@

build/app.res: src/app.rc src/app.manifest src/app.ico | build
	$(WINDRES) --codepage=65001 -O coff -i src/app.rc -o build/app.res

dist/Mytools.exe: $(SRC_UI) $(SRC_LIB) build/app.res | dist
	$(CC_WIN) $(CFLAGS_WIN) -o $@ $(SRC_UI) $(SRC_LIB) build/app.res $(LDFLAGS_WIN)

win: dist/Mytools.exe

build/selftest.exe: tests/test_tools.c $(SRC_LIB) | build
	$(CC_WIN) -std=c11 -O2 -Wall -Wextra -o $@ tests/test_tools.c $(SRC_LIB) -static -static-libgcc

clean:
	rm -rf build dist/Mytools.exe
