CC = gcc
ARCH ?= native
SDL_CFLAGS ?= $(shell pkg-config --cflags sdl3 2>/dev/null)
SDL_LIBS ?= $(shell pkg-config --libs sdl3 2>/dev/null || echo -lSDL3)
SRC := $(wildcard runtime/*.c gen/*.c)
CFLAGS := -O3 -march=$(ARCH) -fno-strict-aliasing -fwrapv -ffp-contract=off -Ihdr -Igen -Iruntime -Ithird_party/dr_libs -MMD $(SDL_CFLAGS)
IRC: $(SRC:.c=.o)
	$(CC) $^ -o IRC.tmp -Llib $(SDL_LIBS) -l:libGL.so.1 -lm -Wl,-rpath,'$$ORIGIN/lib'
	mv IRC.tmp IRC
-include $(SRC:.c=.d)
