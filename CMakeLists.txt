cmake_minimum_required(VERSION 3.20)

project(Rainbow VERSION 0.1.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(RAINBOW_BUILD_TESTS "Build Rainbow tests" ON)
option(RAINBOW_BUILD_BENCHMARKS "Build Rainbow benchmarks" ON)
option(RAINBOW_ENABLE_SANITIZERS "Enable address and undefined behaviour sanitizers" OFF)
option(RAINBOW_ENABLE_LTO "Enable link-time optimization in Release builds" OFF)

find_package(Threads REQUIRED)

add_library(rainbow_core STATIC
    src/core/types.cpp
    src/core/bitboard.cpp
    src/core/attacks.cpp
    src/board/zobrist.cpp
    src/board/board.cpp
    src/position/position.cpp
    src/movegen/movegen.cpp
    src/evaluation/evaluate.cpp
    src/evaluation/pawn_structure.cpp
    src/evaluation/king_safety.cpp
    src/nnue/nnue.cpp
    src/transposition/transposition_table.cpp
    src/search/move_ordering.cpp
    src/search/time_manager.cpp
    src/search/search.cpp
    src/search/searcher.cpp
    src/uci/uci.cpp
)
target_include_directories(rainbow_core PUBLIC src)
target_link_libraries(rainbow_core PUBLIC Threads::Threads)

add_executable(rainbow src/main.cpp)
target_link_libraries(rainbow PRIVATE rainbow_core)
set_target_properties(rainbow PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

function(rainbow_set_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
    endif()
endfunction()

rainbow_set_warnings(rainbow_core)
rainbow_set_warnings(rainbow)

# MinGW builds are statically linked so rainbow.exe runs on Windows machines
# without an MSYS2/MinGW runtime installation. MSVC uses its own runtime.
if(MINGW)
    target_link_options(rainbow_core PUBLIC -static)
endif()

if(RAINBOW_ENABLE_LTO AND NOT MSVC AND NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
    include(CheckIPOSupported)
    check_ipo_supported(RESULT RAINBOW_IPO_OK OUTPUT RAINBOW_IPO_OUTPUT)
    if(RAINBOW_IPO_OK)
        set_target_properties(rainbow_core PROPERTIES INTERPROCEDURAL_OPTIMIZATION TRUE)
    else()
        message(WARNING "LTO requested but not supported: ${RAINBOW_IPO_OUTPUT}")
    endif()
endif()

if(RAINBOW_ENABLE_SANITIZERS AND NOT MSVC)
    target_compile_options(rainbow_core PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(rainbow_core PUBLIC -fsanitize=address,undefined)
endif()

if(RAINBOW_BUILD_TESTS)
    enable_testing()
    add_executable(rainbow_tests tests/unit/engine_tests.cpp)
    target_link_libraries(rainbow_tests PRIVATE rainbow_core)
    rainbow_set_warnings(rainbow_tests)
    add_test(NAME unit COMMAND rainbow_tests)

    add_executable(rainbow_perft tests/perft/perft_main.cpp)
    target_link_libraries(rainbow_perft PRIVATE rainbow_core)
    rainbow_set_warnings(rainbow_perft)
    add_test(NAME perft_suite COMMAND rainbow_perft --suite)

    add_executable(rainbow_regression tests/regression/regression_tests.cpp)
    target_link_libraries(rainbow_regression PRIVATE rainbow_core)
    rainbow_set_warnings(rainbow_regression)
    add_test(NAME regression COMMAND rainbow_regression)

    add_executable(rainbow_tactical tests/tactical/tactical_tests.cpp)
    target_link_libraries(rainbow_tactical PRIVATE rainbow_core)
    rainbow_set_warnings(rainbow_tactical)
    add_test(NAME tactical COMMAND rainbow_tactical)

    find_program(RAINBOW_PYTHON NAMES python3 python)
    if(RAINBOW_PYTHON)
        add_test(NAME uci_smoke
                 COMMAND ${RAINBOW_PYTHON} ${CMAKE_SOURCE_DIR}/tests/uci/uci_smoke.py $<TARGET_FILE:rainbow>)
        set_tests_properties(uci_smoke PROPERTIES TIMEOUT 180)
    endif()
endif()

if(RAINBOW_BUILD_BENCHMARKS)
    add_executable(rainbow_bench benchmarks/bench.cpp)
    target_link_libraries(rainbow_bench PRIVATE rainbow_core)
    rainbow_set_warnings(rainbow_bench)
    set_target_properties(rainbow_bench PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
endif()
