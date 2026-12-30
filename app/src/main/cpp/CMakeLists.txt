cmake_minimum_required(VERSION 3.22.1)
project(skynox LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ShadowHook ships as a prefab package (com.bytedance.android:shadowhook:1.0.10).
find_package(shadowhook REQUIRED CONFIG)

set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui)
# Input is translated from Android's AInputQueue by core/InputInterceptor.cpp and fed directly to
# Dear ImGui's IO events, so imgui_impl_android.cpp is intentionally not compiled.
set(IMGUI_SOURCES
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)

# Explicit, non-recursive globs: the source tree is exactly two levels deep and third_party must
# never be walked by a recursive glob.
file(GLOB SKYNOX_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/core/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/graphics/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/graphics/PostFX/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/visual/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/hud/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/performance/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/pvp/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/modules/utility/*.cpp
)
# Hard guarantee: nothing from third_party (ImGui examples, demos) can ever enter the target.
list(FILTER SKYNOX_SOURCES EXCLUDE REGEX "third_party")

add_library(skynox SHARED ${SKYNOX_SOURCES} ${IMGUI_SOURCES})

target_include_directories(skynox PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
)

target_compile_definitions(skynox PRIVATE
    IMGUI_IMPL_OPENGL_ES3
    SKYNOX_VERSION="1.0.0"
)

target_compile_options(skynox PRIVATE
    -Wall
    -Wextra
    -Wno-unused-parameter
    -fvisibility=hidden
)

target_link_libraries(skynox
    shadowhook::shadowhook
    android
    EGL
    GLESv3
    log
    z
    dl
)
