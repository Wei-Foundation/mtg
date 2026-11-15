# Wei Studio - Qt 6 Widgets IDE for the Wei language.
# Build example (Windows / MinGW):
#   cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=G:/Qt/6.10.1/mingw_64
#   cmake --build build
cmake_minimum_required(VERSION 3.20)

project(WeiStudio VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/config.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/config.h"
    @ONLY
)

set(WEI_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")

# ---- Qt-free core + unit test -------------------------------------------------
add_executable(WeiCoreTest
    src/wei_core.cpp
    tests/core_test.cpp
)
target_include_directories(WeiCoreTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

# ---- Headless smoke test (Qt Core only) ---------------------------------------
add_executable(WeiStudioSmoke
    src/wei_core.cpp
    src/Compiler.cpp
    src/Compiler.h
    tests/qt_smoke.cpp
)
target_include_directories(WeiStudioSmoke PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src" "${WEI_GENERATED_INCLUDE_DIR}")
target_link_libraries(WeiStudioSmoke PRIVATE Qt6::Core)

# ---- Desktop IDE --------------------------------------------------------------
qt_add_executable(WeiStudio WIN32 MANUAL_FINALIZATION
    src/main.cpp
    src/wei_core.cpp
    src/wei_core.h
    src/WeiHighlighter.cpp
    src/WeiHighlighter.h
    src/CodeEditor.cpp
    src/CodeEditor.h
    src/Compiler.cpp
    src/Compiler.h
    src/MainWindow.cpp
    src/MainWindow.h
)
target_include_directories(WeiStudio PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src" "${WEI_GENERATED_INCLUDE_DIR}")
target_link_libraries(WeiStudio PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)

if(MSVC)
    # Source files contain UTF-8 Chinese keywords and diagnostics.
    target_compile_options(WeiStudio PRIVATE /utf-8)
    target_compile_options(WeiStudioSmoke PRIVATE /utf-8)
    target_compile_options(WeiCoreTest PRIVATE /utf-8)
endif()

qt_finalize_executable(WeiStudio)
