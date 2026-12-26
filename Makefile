CC ?= cc
CFLAGS ?= -O2 -Wall
SDL_CFLAGS = $(shell sdl2-config --cflags)
SDL_LIBS = $(shell sdl2-config --libs)
SRC = src/phase.c src/vendor/cJSON.c
HDR = src/sample_editor.h src/project_menu.h src/blocks.h src/bank.h src/midi_usb.h src/glyphs.h src/vendor/cJSON.h
FB = src/console/console.c src/console/audio_init.c src/vendor/cJSON.c
.PHONY: all run check usb web
all: build/phase1200
build:
	mkdir -p build
build/phase1200: $(SRC) $(HDR) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=gnu11 $(SDL_CFLAGS) $(SRC) $(LDFLAGS) $(SDL_LIBS) -lm -o $@
build/phase-fb: $(FB) $(HDR) src/phase.c src/console/console.h src/console/shared_audio.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=gnu11 -D_GNU_SOURCE -DPHASE_SHARED_AUDIO -Isrc/console $(SDL_CFLAGS) $(FB) $(LDFLAGS) $(SDL_LIBS) -lm -pthread -o $@
run: build/phase1200
	mkdir -p build/session/Samples
	cp demos/*.phase.json build/session/
	cd build/session && ../phase1200
check: build/phase1200
	python3 tools/check.py
usb: build/phase1200
	python3 tools/package.py usb
web:
	python3 tools/package.py web
