CXX ?= g++
CXXFLAGS ?= -O2 -g
F := -std=c++20 -fPIC -fvisibility=hidden -Wall -Wextra -Wno-missing-field-initializers -Wno-misleading-indentation -DVK_NO_PROTOTYPES -DIMGUI_IMPL_VULKAN_NO_PROTOTYPES -DIMGUI_DISABLE_DEMO_WINDOWS -Ithird_party/imgui
IM := $(addprefix third_party/imgui/,imgui.cpp imgui_draw.cpp imgui_tables.cpp imgui_widgets.cpp backends/imgui_impl_vulkan.cpp)
CORE := $(patsubst %.cpp,build/%.o,src/map_data.cpp src/progress.cpp src/pins.cpp src/map_view.cpp src/map_ui.cpp src/gfx.cpp $(IM))
all: out/yharnam-preview out/libyharnam_map.so
build/quad.vert.h: shaders/quad.vert ; @mkdir -p build; glslangValidator -V --vn kQuadVert -o $@ $< >/dev/null
build/compose.frag.h: shaders/compose.frag ; @mkdir -p build; glslangValidator -V --vn kComposeFrag -o $@ $< >/dev/null
build/src/gfx.o: build/quad.vert.h build/compose.frag.h
build/%.o: %.cpp $(wildcard src/*.h) ; @mkdir -p $(dir $@); $(CXX) $(F) $(CXXFLAGS) -c $< -o $@
out/yharnam-preview: $(CORE) build/src/preview.o build/third_party/imgui/backends/imgui_impl_sdl3.o ; @mkdir -p out; $(CXX) $^ -o $@ -lSDL3 -ldl
out/libyharnam_map.so: $(CORE) build/src/layer.o build/src/block.o build/src/game.o layer/exports.map ; $(CXX) -shared -Wl,-z,defs -Wl,-z,nodelete -Wl,-Bsymbolic -static-libstdc++ -static-libgcc -Wl,--version-script=layer/exports.map $(filter %.o,$^) -o $@ -ldl -lpthread
test: out/mock-game out/libyharnam_map.so out/floors out/pad out/state
	./out/state out
	./out/floors | tail -1
	./out/pad
	./tests/run.sh
out/state: tests/state.cpp build/src/progress.o build/src/pins.o build/src/map_data.o $(wildcard src/*.h) ; @mkdir -p out; $(CXX) $(F) $(CXXFLAGS) $(filter-out %.h,$^) -o $@
out/mock-game: tests/mock_game.cpp ; $(CXX) -std=c++20 $(CXXFLAGS) -Wall -rdynamic $(MOCKFLAGS) $< -o $@ -lvulkan -lSDL3 -ldl
out/floors: tests/floors.cpp src/map_data.cpp ; $(CXX) -std=c++20 $(CXXFLAGS) $^ -o $@
out/pad: tests/pad.cpp build/src/map_data.o build/src/progress.o build/src/pins.o build/src/map_view.o build/src/map_ui.o $(filter-out %vulkan.o,$(patsubst %.cpp,build/%.o,$(IM))) $(wildcard src/*.h) ; $(CXX) $(F) $(CXXFLAGS) $(filter-out %.h,$^) -o $@
clean: ; rm -rf build out
