CXX ?= g++
CXXFLAGS = -std=c++11 -O2 -Wall -Iinclude -Isrc
EMCC ?= emcc
DOCKER ?= docker
PACK_IMAGE = btf-demo-packaging

ENGINE_SRCS = \
	src/engine/video.cpp \
	src/engine/resource.cpp \
	src/engine/vm.cpp \
	src/engine/sound.cpp \
	src/engine/game_data_rom.cpp \
	src/hal/display.cpp \
	src/hal/storage.cpp

DESKTOP_SRCS = src/desktop/main_sdl.cpp $(ENGINE_SRCS)
HEADLESS_SRCS = src/headless/btf_headless.cpp $(ENGINE_SRCS)

SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null)
SDL_LIBS   := $(shell sdl2-config --libs 2>/dev/null)

BIN_DIR = bin
DIST_DIR = dist
RELEASE_DEPS = $(DESKTOP_SRCS) $(wildcard data/*) $(wildcard src/*/*.h) tools/embed_data.py
DOCKER_BUILD = $(DOCKER) run --rm --user $$(id -u):$$(id -g) -e RELEASE_SRCS="$(DESKTOP_SRCS)" \
	-v "$(CURDIR)":/src -w /src $(PACK_IMAGE) sh packaging/build_native.sh

.PHONY: all desktop headless run run-headless web linux windows pack-image consoles fetch-emulators verify-demo clean

all: desktop headless

desktop: $(BIN_DIR)/btf-desktop
headless: $(BIN_DIR)/btf-headless

$(BIN_DIR)/btf-desktop: $(DESKTOP_SRCS)
	@mkdir -p $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $(SDL_CFLAGS) $(DESKTOP_SRCS) $(SDL_LIBS) -o $@

$(BIN_DIR)/btf-headless: $(HEADLESS_SRCS)
	@mkdir -p $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $(HEADLESS_SRCS) -o $@

run: desktop
	./$(BIN_DIR)/btf-desktop

run-headless: headless
	./$(BIN_DIR)/btf-headless --ticks 300 --inspect-vars

pack-image:
	$(DOCKER) build -q -t $(PACK_IMAGE) packaging

linux: $(DIST_DIR)/beyond-the-fissure-linux
$(DIST_DIR)/beyond-the-fissure-linux: $(RELEASE_DEPS) packaging/build_native.sh | pack-image
	@mkdir -p $(DIST_DIR)
	$(DOCKER_BUILD) linux

windows: $(DIST_DIR)/beyond-the-fissure-windows.exe
$(DIST_DIR)/beyond-the-fissure-windows.exe: $(RELEASE_DEPS) packaging/build_native.sh | pack-image
	@mkdir -p $(DIST_DIR)
	$(DOCKER_BUILD) windows

web: $(DIST_DIR)/web/game.js
$(DIST_DIR)/web/game.js: $(RELEASE_DEPS)
	@mkdir -p $(DIST_DIR)/web
	python3 tools/embed_data.py data $(DIST_DIR)/web/embedded_data.cpp
	$(EMCC) $(CXXFLAGS) -sDEFAULT_TO_CXX -DBTF_EMBED_DATA -sUSE_SDL=2 $(DESKTOP_SRCS) $(DIST_DIR)/web/embedded_data.cpp -o $@ \
		-sASYNCIFY -sSTACK_SIZE=1MB -sALLOW_MEMORY_GROWTH -sEXIT_RUNTIME -sENVIRONMENT=web \
		-sINCOMING_MODULE_JS_API=canvas,wasmBinary,print,printErr,onExit,onAbort
	@rm -f $(DIST_DIR)/web/embedded_data.cpp

consoles:
	python3 consoles/build.py $(CONSOLES)

fetch-emulators:
	bash emulators/fetch_cores.sh

verify-demo:
	cd demo && sha256sum -c SHA256SUMS.txt

clean:
	rm -rf $(BIN_DIR) $(DIST_DIR)
