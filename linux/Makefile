# Winged Breakfast for Linux. Needs gcc (or clang), make and the SDL2 development files:
#   Debian/Ubuntu: sudo apt install build-essential libsdl2-dev
#   Fedora:        sudo dnf install gcc make SDL2-devel
#   Arch:          sudo pacman -S base-devel sdl2
#
# SDL_PREFIX points at an SDL2 unpacked somewhere other than the system folders.

CC      ?= cc
CFLAGS  ?= -O2
PREFIX  ?= $(HOME)/.local

ifdef SDL_PREFIX
SDL_CFLAGS := -I$(SDL_PREFIX)/usr/include/SDL2 -I$(SDL_PREFIX)/usr/include -I$(SDL_PREFIX)/usr/include/x86_64-linux-gnu -D_REENTRANT
SDL_LIBS   := -L$(SDL_PREFIX)/usr/lib/x86_64-linux-gnu -Wl,--unresolved-symbols=ignore-in-shared-libs -lSDL2
else
SDL_CFLAGS := $(shell sdl2-config --cflags)
SDL_LIBS   := $(shell sdl2-config --libs)
endif

SPRITES := $(wildcard ../sprites/flap_*.png ../sprites/toast_*.png)

winged-breakfast: winged-breakfast.c font.h font.png stb_image.h $(SPRITES)
	$(CC) $(CFLAGS) -std=c99 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wno-unused-function -Wno-missing-field-initializers $(SDL_CFLAGS) -o $@ winged-breakfast.c $(SDL_LIBS) -lm
	strip $@

install: winged-breakfast
	install -Dm755 winged-breakfast $(PREFIX)/bin/winged-breakfast
	install -Dm644 winged-breakfast.desktop $(PREFIX)/share/applications/winged-breakfast.desktop
	install -Dm644 winged-breakfast-settings.desktop $(PREFIX)/share/applications/winged-breakfast-settings.desktop

uninstall:
	rm -f $(PREFIX)/bin/winged-breakfast $(PREFIX)/share/applications/winged-breakfast.desktop \
	      $(PREFIX)/share/applications/winged-breakfast-settings.desktop

clean:
	rm -f winged-breakfast

.PHONY: install uninstall clean
