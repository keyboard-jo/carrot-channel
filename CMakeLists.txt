cmake_minimum_required(VERSION 3.14)

project(carrot-spsc
    VERSION 0.1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CARROT_ENABLE_SANITIZERS "Enable runtime sanitizers (ASan, UBSan, TSan)" OFF)

# ------------------------------------------------------------------------------
# Sanitizer Configuration (Linux / POSIX only)
# ------------------------------------------------------------------------------
if(CARROT_ENABLE_SANITIZERS)
    if(WIN32)
        message(WARNING "Sanitizers are disabled on Windows builds due to platform toolchain limitations. Run sanitizers on Linux instead.")
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        set(CARROT_SANITIZER_TYPE "address" CACHE STRING "Sanitizer type: address or thread")

        # Suppress GCC cacheline interference size warning
        add_compile_options(-Wno-interference-size)

        if(CARROT_SANITIZER_TYPE STREQUAL "address")
            message(STATUS "Sanitizers Enabled: AddressSanitizer (ASan) & UndefinedBehaviorSanitizer (UBSan)")
            add_compile_options(
                -fsanitize=address 
                -fsanitize=undefined 
                -fno-omit-frame-pointer 
                -fno-sanitize-recover=all
            )
            add_link_options(-fsanitize=address -fsanitize=undefined)
        elseif(CARROT_SANITIZER_TYPE STREQUAL "thread")
            message(STATUS "Sanitizers Enabled: ThreadSanitizer (TSan)")
            add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
            add_link_options(-fsanitize=thread)
        endif()
    endif()
endif()

# Static linking for MinGW (applied when sanitizers aren't active)
if(MINGW)
    add_link_options(-static -static-libgcc -static-libstdc++)
endif()

# ------------------------------------------------------------------------------
# Library Targets
# ------------------------------------------------------------------------------
add_library(carrot-spsc INTERFACE)
add_library(carrot-spsc::carrot-spsc ALIAS carrot-spsc)

target_include_directories(carrot-spsc
    INTERFACE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_compile_features(carrot-spsc INTERFACE cxx_std_20)

set(CARROT_IS_TOP_LEVEL OFF)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    set(CARROT_IS_TOP_LEVEL ON)
endif()

option(CARROT_BUILD_EXAMPLES "Build examples" ${CARROT_IS_TOP_LEVEL})
option(CARROT_BUILD_TESTS "Build unit tests" ${CARROT_IS_TOP_LEVEL})
option(CARROT_BUILD_BENCHMARKS "Build benchmarks" ${CARROT_IS_TOP_LEVEL})

if(CARROT_BUILD_EXAMPLES)
    add_executable(spsc_example examples/example_spsc.cpp)
    target_link_libraries(spsc_example PRIVATE carrot-spsc)
endif()

# Fetch Catch2 if tests OR benchmarks are enabled
if(CARROT_BUILD_TESTS OR CARROT_BUILD_BENCHMARKS)
    include(FetchContent)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG        v3.8.1
    )
    FetchContent_MakeAvailable(Catch2)
endif()

if(CARROT_BUILD_TESTS)
    include(CTest)
    enable_testing()

    add_executable(spsc_test tests/test_spsc.cpp)
    target_link_libraries(spsc_test 
        PRIVATE 
            carrot-spsc 
            Catch2::Catch2WithMain
    )

    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
    include(Catch)
    catch_discover_tests(spsc_test)
endif()

if(CARROT_BUILD_BENCHMARKS)
    add_executable(spsc_benchmark tests/benchmark_spsc.cpp)
    target_link_libraries(spsc_benchmark 
        PRIVATE 
            carrot-spsc 
            Catch2::Catch2WithMain
    )

    if(MSVC)
        target_compile_options(spsc_benchmark PRIVATE /O2 /Ob2)
    else()
        target_compile_options(spsc_benchmark PRIVATE -O3 -DNDEBUG)
    endif()
endif()