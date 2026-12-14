# PC のシミュレーター。先に firmware で pio run をしておく（M5GFX をそこから使う）
#   cmake -S sim -B sim/build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build sim/build
# SDL2 は sim/SDL2（公式の SDL2-devel-2.32.10-mingw.zip の x86_64-w64-mingw32 の中身）。git に入れない
cmake_minimum_required(VERSION 3.20)
project(qzss_sim C CXX)
set(CMAKE_CXX_STANDARD 17)
set(GFX ${CMAKE_SOURCE_DIR}/../firmware/.pio/libdeps/cardputer/M5GFX/src)
set(SDL ${CMAKE_SOURCE_DIR}/SDL2)

file(GLOB_RECURSE GFX_SRC ${GFX}/lgfx/*.cpp ${GFX}/lgfx/*.c)
file(GLOB CORE_SRC ${CMAKE_SOURCE_DIR}/../firmware/src/core/*.cpp)
add_library(m5gfx STATIC ${GFX}/M5GFX.cpp ${GFX_SRC})
target_compile_options(m5gfx PRIVATE -w)
target_include_directories(m5gfx PUBLIC ${GFX} ${SDL}/include/SDL2)
target_compile_definitions(m5gfx PUBLIC LGFX_SDL M5GFX_BOARD=board_M5Cardputer M5GFX_SCALE=3 SDL_MAIN_HANDLED)

add_executable(qzss_sim main.cpp ${CORE_SRC})
target_link_libraries(qzss_sim PRIVATE m5gfx ${SDL}/lib/libSDL2.a
    setupapi winmm imm32 version ole32 oleaut32 gdi32 user32 shell32 advapi32 -static)
