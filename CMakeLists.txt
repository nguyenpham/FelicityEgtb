# ============================================================================
#  Felicity EGTB - endgame tablebase generator and prober for chess and xiangqi
#
#  Copyright (c) 2024-2026 Nguyen Hong Pham. MIT license, see README.md.
#
#  ---------------------------------------------------------------------------
#
#  Two executables are produced from the same sources, compiled twice, and the
#  checksum tool fegtbsum (no board code):
#
#      fegtb      chess     (_CHESS_    _FELICITY_CHESS_)
#      fegtbxq    xiangqi   (_XIANGQI_  _FELICITY_XQ_)
#
#  They are two binaries because src/base/types.h selects the board geometry and
#  the piece enum with the preprocessor, so a translation unit serves one family
#  (the same design as the Banksia tournament manager).
#
#  Build:
#      cmake -S . -B build              # Release by default
#      cmake --build build -j
#      build/bin/fegtbxq -h
#
#  Options:
#      -DFEGTB_BUILD_CHESS=OFF          skip the chess binary
#      -DFEGTB_BUILD_XQ=OFF             skip the xiangqi binary
#      -DFEGTB_SANITIZE=address         address + undefined behaviour sanitizers
#      -DFEGTB_SANITIZE=thread          thread sanitizer
#
#  Nothing but a C++20 compiler (and C for LZMA) is needed.
# ============================================================================

cmake_minimum_required(VERSION 3.16)

project(FelicityEgtb
    VERSION 1.0.0
    DESCRIPTION "Felicity endgame tablebases for chess and xiangqi"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)

option(FEGTB_BUILD_CHESS "Build the chess binary (fegtb)"     ON)
option(FEGTB_BUILD_XQ    "Build the xiangqi binary (fegtbxq)" ON)
set(FEGTB_SANITIZE "" CACHE STRING "Sanitizer: address, thread or empty")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "RelWithDebInfo")
    message(STATUS "FelicityEgtb: no build type given, using Release")
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

set(SRC "${CMAKE_CURRENT_SOURCE_DIR}/src")

# ----------------------------------------------------------------------------
#  Sources
# ----------------------------------------------------------------------------

file(GLOB FEGTB_LIB CONFIGURE_DEPENDS
    "${SRC}/base/*.cpp"               # simplified copy of Banksia's core
    "${SRC}/fegtb/*.cpp"              # prober, the same files as in Banksia
    "${SRC}/fegtbgen/*.cpp"           # generator
    "${SRC}/3rdparty/lzma/*.c"
)

file(GLOB FEGTB_CHESS CONFIGURE_DEPENDS "${SRC}/chess/*.cpp")
file(GLOB FEGTB_XQ    CONFIGURE_DEPENDS "${SRC}/xq/*.cpp")

file(GLOB FEGTB_3RDPARTY CONFIGURE_DEPENDS "${SRC}/3rdparty/*/*.c")
if(MSVC)
    set_source_files_properties(${FEGTB_3RDPARTY} PROPERTIES COMPILE_OPTIONS "/W0")
else()
    set_source_files_properties(${FEGTB_3RDPARTY} PROPERTIES COMPILE_OPTIONS "-w")
endif()

find_package(Threads REQUIRED)

# Compile settings shared by the library objects, the program and the tools.
function(fegtb_settings target family)
    if(family STREQUAL "chess")
        target_compile_definitions(${target} PRIVATE _CHESS_ _FELICITY_CHESS_)
    else()
        target_compile_definitions(${target} PRIVATE _XIANGQI_ _FELICITY_XQ_)
    endif()

    target_compile_definitions(${target} PRIVATE _7ZIP_ST)
    target_include_directories(${target} PRIVATE "${SRC}")

    if(MSVC)
        target_compile_options(${target} PRIVATE /W3)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()

    if(FEGTB_SANITIZE STREQUAL "address")
        target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(${target} PRIVATE -fsanitize=address,undefined)
    elseif(FEGTB_SANITIZE STREQUAL "thread")
        target_compile_options(${target} PRIVATE -fsanitize=thread)
        target_link_options(${target} PRIVATE -fsanitize=thread)
    endif()
endfunction()

# target: the program name; family: chess or xiangqi; suffix: added to tool names
function(fegtb_add_target target family suffix)
    set(objs ${target}_objs)
    if(family STREQUAL "chess")
        add_library(${objs} OBJECT ${FEGTB_LIB} ${FEGTB_CHESS})
    else()
        add_library(${objs} OBJECT ${FEGTB_LIB} ${FEGTB_XQ})
    endif()
    fegtb_settings(${objs} ${family})

    add_executable(${target} "${SRC}/mainegtb.cpp" $<TARGET_OBJECTS:${objs}>)
    fegtb_settings(${target} ${family})
    target_link_libraries(${target} PRIVATE Threads::Threads)
    install(TARGETS ${target} RUNTIME DESTINATION bin)

    # The perpetual check/chase searches recurse once per position of a line, and a check line has no length
    # limit, so the default Windows stack is not enough. 256 MB reserved for every thread (Windows threads
    # take the executable's reserve); only what is used is committed.
    if(WIN32)
        if(MSVC)
            target_link_options(${target} PRIVATE /STACK:268435456)
        else()
            target_link_options(${target} PRIVATE -Wl,--stack,268435456)
        endif()
    endif()

endfunction()

# fegtbsum: stamps and verifies the checksum in the header of the files; no board code
add_executable(fegtbsum "${SRC}/fegtbsum.cpp" "${SRC}/fegtb/fegtbchecksum.cpp")
target_include_directories(fegtbsum PRIVATE "${SRC}")
install(TARGETS fegtbsum RUNTIME DESTINATION bin)

if(FEGTB_BUILD_CHESS)
    fegtb_add_target(fegtb chess "")
endif()

if(FEGTB_BUILD_XQ)
    fegtb_add_target(fegtbxq xiangqi -xq)
endif()

message(STATUS "FelicityEgtb ${PROJECT_VERSION}: chess=${FEGTB_BUILD_CHESS} xiangqi=${FEGTB_BUILD_XQ} sanitize=${FEGTB_SANITIZE}")
