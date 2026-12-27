CXX ?= g++
CXXFLAGS = -std=c++11 -O2 -Wall -Icore/include -Icore/src

ENGINE_SRCS = \
	core/src/engine/video.cpp \
	core/src/engine/resource.cpp \
	core/src/engine/vm.cpp \
	core/src/engine/sound.cpp \
	core/src/engine/game_data_rom.cpp \
	core/src/hal/display.cpp \
	core/src/hal/storage.cpp

DESKTOP_SRCS = core/src/desktop/main_sdl.cpp $(ENGINE_SRCS)
HEADLESS_SRCS = core/src/headless/btf_headless.cpp $(ENGINE_SRCS)

SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null)
SDL_LIBS   := $(shell sdl2-config --libs 2>/dev/null)

BIN_DIR = bin

.PHONY: all desktop headless clean

all: desktop headless

desktop: $(BIN_DIR)/aw-desktop
headless: $(BIN_DIR)/aw-headless

$(BIN_DIR)/aw-desktop: $(DESKTOP_SRCS)
	@mkdir -p $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $(SDL_CFLAGS) $(DESKTOP_SRCS) $(SDL_LIBS) -o $@

$(BIN_DIR)/aw-headless: $(HEADLESS_SRCS)
	@mkdir -p $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $(HEADLESS_SRCS) -o $@

clean:
	rm -rf $(BIN_DIR)
