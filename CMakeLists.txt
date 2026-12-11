cmake_minimum_required(VERSION 3.16)
project(touhou14 C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# upstream/ is eagler-touhou at UPSTREAM_COMMIT with scripts/apply_native.py
# applied (scripts/fetch_upstream.sh).
set(UP ${CMAKE_SOURCE_DIR}/upstream)
set(RT ${UP}/ports/th14/runtimes/th12)
set(IMGUI ${UP}/common/third_party/imgui)
file(GLOB GAME_SOURCES CONFIGURE_DEPENDS ${RT}/th12_web/cpp/game/*.cpp)
set(HOST_SOURCES
    ${RT}/th12_web/cpp/sdl/Application.cpp
    ${RT}/th12_web/cpp/sdl/AudioDevice.cpp
    ${RT}/th12_web/cpp/sdl/FontDevice.cpp
    ${RT}/th12_web/cpp/sdl/GraphicsDevice.cpp
    ${RT}/th12_web/cpp/sdl/PracticeUiTh14.cpp
    ${RT}/portable/sdl/Renderer.cpp
    ${IMGUI}/imgui.cpp ${IMGUI}/imgui_draw.cpp ${IMGUI}/imgui_tables.cpp
    ${IMGUI}/imgui_widgets.cpp ${IMGUI}/imgui_freetype.cpp
    native/Host.cpp native/Fonts.cpp native/Ptr32.cpp native/Pad.cpp native/LoadingScreen.cpp native/ProgramCache.cpp native/Parallel.cpp ${CMAKE_BINARY_DIR}/generated/cp932_table.inc)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/generated/cp932_table.inc
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/generated
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/gen_cp932.py ${CMAKE_BINARY_DIR}/generated/cp932_table.inc
    DEPENDS ${CMAKE_SOURCE_DIR}/scripts/gen_cp932.py VERBATIM)

add_library(th14_core OBJECT ${GAME_SOURCES} ${HOST_SOURCES})
target_include_directories(th14_core PUBLIC native native/shim ${CMAKE_BINARY_DIR}/generated ${IMGUI} ${UP}/common/include)
# The upstream single-threaded browser core's code-generation contract: no
# FMA contraction (float results bit-exact with the original), no strict
# aliasing, no exceptions/RTTI.
target_compile_options(th14_core PUBLIC
    -O2 -ffp-contract=off -fno-strict-aliasing
    $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti -include ${CMAKE_SOURCE_DIR}/native/NativeCompat.hpp>
    -Wno-attributes -Wno-multichar -Wno-misleading-indentation -Wno-parentheses
    $<$<CXX_COMPILER_ID:GNU>:-Wno-class-memaccess>)
target_compile_definitions(th14_core PUBLIC
    PORT_TITLE=14 TH14_ENABLE_THPRAC=1 TH_NATIVE_PLATFORM=1 TH11_DEVELOPMENT_HARNESS=0
    TH_ENABLE_THCRAP=1 IMGUI_DISABLE_WIN32_FUNCTIONS TH14_NATIVE_BGM=1 TH14_NATIVE_FONTS=1 TH14_NATIVE_PRESENT=1 TH14_FAST_LZSS=1 TH14_AUDIO_THREAD=1 TH14_LAZY_ARCHIVE=1 TH14_LOADING_SCREEN=1 TH14_FAST_PIXELS=1 TH14_PROGRAM_CACHE=1 TH14_WARM_BRAKE=1 TH14_FAST_RESAMPLE=1)

add_executable(touhou14 native/main.cpp)
target_link_libraries(touhou14 PRIVATE th14_core)

set(TH14_SDL3_PREFIX "$ENV{TH14_SDL3_PREFIX}" CACHE PATH "SDL3 + SDL3_ttf install prefix")
if(NINTENDO_SWITCH)
    # ---- Nintendo Switch (devkitA64 toolchain; scripts/build_switch.sh) ----
    if(NOT DEFINED ENV{DEVKITPRO})
        set(ENV{DEVKITPRO} "/opt/devkitpro")
    endif()
    set(DKP "$ENV{DEVKITPRO}")
    target_compile_definitions(th14_core PUBLIC __SWITCH__ TH14_SWITCH_PAD=1 TH14_FIXED_RENDER_WIDTH=960)
    target_include_directories(th14_core PUBLIC ${TH14_SDL3_PREFIX}/include
        ${DKP}/portlibs/switch/include ${DKP}/portlibs/switch/include/freetype2 ${DKP}/libnx/include)
    target_link_directories(touhou14 PRIVATE ${TH14_SDL3_PREFIX}/lib ${DKP}/portlibs/switch/lib ${DKP}/libnx/lib)
    # Static link order: dependents first.
    target_link_libraries(touhou14 PRIVATE SDL3_ttf SDL3 freetype harfbuzz bz2 png z EGL glapi drm_nouveau GLESv2 nx m)
    nx_generate_nacp(OUTPUT "${CMAKE_BINARY_DIR}/touhou14-base.nacp"
        NAME "Touhou 14: Double Dealing Character"
        AUTHOR "ZUN / Team Shanghai Alice"
        VERSION "1.00b-r1")
    # The original Japanese title in the Japanese slot only (as the other ports).
    add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/touhou14.nacp"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/nacp_lang.py"
                "${CMAKE_BINARY_DIR}/touhou14-base.nacp" "${CMAKE_BINARY_DIR}/touhou14.nacp"
                --lang Japanese --name "東方輝針城　～ Double Dealing Character." --author "上海アリス幻樂団"
                --fill-empty-name "Touhou 14: Double Dealing Character" --fill-empty-author "ZUN / Team Shanghai Alice"
        DEPENDS "${CMAKE_BINARY_DIR}/touhou14-base.nacp" "${CMAKE_SOURCE_DIR}/scripts/nacp_lang.py" VERBATIM)
    nx_create_nro(touhou14
        ICON "${CMAKE_SOURCE_DIR}/platform/switch/icon.jpg"
        NACP "${CMAKE_BINARY_DIR}/touhou14.nacp")
else()
    # Linux test build against a static SDL3 / SDL3_ttf (TH14_SDL3_PREFIX).
    find_package(Freetype REQUIRED)
    target_include_directories(th14_core PUBLIC ${TH14_SDL3_PREFIX}/include ${FREETYPE_INCLUDE_DIRS})
    target_link_libraries(touhou14 PRIVATE ${TH14_SDL3_PREFIX}/lib/libSDL3_ttf.a ${TH14_SDL3_PREFIX}/lib/libSDL3.a
        ${FREETYPE_LIBRARIES} EGL GLESv2 m dl pthread)
endif()
