# Qmunana — dual-screen QQ Music client for BananaOS / RG DS Plus.
#   host:   make run / make shot
#   device: make libs device deploy run-device   (HOST=<ip>)
CXX      ?= clang++
SDLCONF  ?= sdl2-config
ZIG      ?= zig
CONNECT  ?= ../testbed/connect.sh
HOST     ?= 192.168.124.62
SDL_INC  ?= /opt/homebrew/include/SDL2
CXXFLAGS ?= -std=c++17 -O2 -g -Wall -Wextra -Wno-unused-parameter
CPPFLAGS := -Isrc $(shell $(SDLCONF) --cflags)
LDLIBS   := $(shell $(SDLCONF) --libs) -lSDL2_ttf
APPVERSION := $(shell tr -d '[:space:]' < VERSION)
CPPFLAGS := -Isrc -DQMUNANA_VERSION=\"$(APPVERSION)\" $(shell $(SDLCONF) --cflags)
SRCS     := src/main.cpp src/top_screen.cpp src/lid_guard.cpp src/lid_watch.cpp src/pad_watch.cpp src/osd_watch.cpp src/mpv_player.cpp src/qq_api.cpp src/qq_login.cpp src/bottom_screen.cpp src/touch_watch.cpp src/ampwatch.cpp src/stb_impl.cpp
TARGET   := build/qmunana
DEV      := build/qmunana-aarch64
STORE_BIN:= build/qmunana-store-aarch64
DEVLIB   := build/devlibs

all: $(TARGET)

$(TARGET): $(SRCS) src/top_screen.h VERSION
	mkdir -p build shots
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $(SRCS) -o $@ $(LDLIBS)

run: $(TARGET)
	./$(TARGET)

shot: $(TARGET)
	./$(TARGET) --shot shots/top.png --at 10

demo: $(TARGET)
	./$(TARGET) --demo

# Cross build for the RG DS Plus.  `make libs` once (copies the device's libs).
$(DEV): $(SRCS) src/top_screen.h src/mpv_player.h VERSION build/mpvdev/libmpv.so
	mkdir -p build
	$(ZIG) c++ -target aarch64-linux-gnu.2.41 -O2 -std=c++17 \
	  -DQMUNANA_VERSION=\"$(APPVERSION)\" -DHAVE_MPV -Isrc -I$(SDL_INC) -Ithird_party/mpv/include $(SRCS) -o $@ \
	  -L$(DEVLIB) -Lbuild/mpvdev -lmpv -lSDL2 -lSDL2_ttf -lfreetype -lbz2 -lpng16 -lz \
	  -Wl,--allow-shlib-undefined \
	  -Wl,-rpath,/data/bili-test/prebuilt/mpv/lib -Wl,-rpath,/data/bili-test/ass-libs \
	  -Wl,-rpath,/data/bili-test/stubs -Wl,-rpath,/usr/lib64 -Wl,-rpath,/usr/lib -no-pie

# Store binary: no absolute device paths; the launch script supplies the bundle libs.
$(STORE_BIN): $(SRCS) src/top_screen.h src/mpv_player.h build/mpvdev/libmpv.so
	mkdir -p build
	$(ZIG) c++ -target aarch64-linux-gnu.2.41 -O2 -std=c++17 \
	  -DQMUNANA_VERSION=\"$(APPVERSION)\" -DHAVE_MPV -Isrc -I$(SDL_INC) -Ithird_party/mpv/include $(SRCS) -o $@ \
	  -L$(DEVLIB) -Lbuild/mpvdev -lmpv -lSDL2 -lSDL2_ttf -lfreetype -lbz2 -lpng16 -lz \
	  -Wl,--allow-shlib-undefined \
	  -Wl,-rpath,'$$ORIGIN/../lib/mpv' -Wl,-rpath,'$$ORIGIN/../lib/ass' \
	  -Wl,-rpath,'$$ORIGIN/../lib/stubs' -Wl,-rpath,/usr/lib64 -Wl,-rpath,/usr/lib -no-pie

store-bin: $(STORE_BIN)

store: $(STORE_BIN)
	./store/package.sh

build/mpvdev/libmpv.so:
	mkdir -p build/mpvdev
	ln -sf "$(abspath store/runtime/mpv/lib/libmpv.so.2)" $@

libs:
	sh scripts/fetch-devlibs.sh $(HOST)

device: $(DEV)

deploy: $(DEV)
	tar -C . -cf - $(DEV) assets device/Qmunana.sh | \
	  $(CONNECT) $(HOST) 'mkdir -p /data/qqtest && tar -C /data/qqtest -xf - && \
	  cp /data/qqtest/device/Qmunana.sh /data/roms/ports/Qmunana.sh && \
	  chmod +x /data/roms/ports/Qmunana.sh'

run-device: deploy
	$(CONNECT) $(HOST) 'printf "%s\n" /data/roms/ports/Qmunana.sh > /run/banana/launch'

clean:
	rm -rf build

.PHONY: all run shot demo libs device deploy run-device store-bin store clean build/mpvdev/libmpv.so
