cmake_minimum_required(VERSION 3.16)
project(usd-lsp-server LANGUAGES C CXX)

# Use archive timestamps when extracting (FetchContent); silences CMP0135 warning
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
option(USE_OPENUSD "Build with OpenUSD adapter (requires vcpkg usd or find_package(pxr))" OFF)

include(FetchContent)
FetchContent_Declare(
    Googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.14.0
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(Googletest)

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/TreeSitterUsd.cmake)

enable_testing()

add_subdirectory(src)
add_subdirectory(tests)
