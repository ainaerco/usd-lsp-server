cmake_minimum_required(VERSION 3.15)
project(prim_index_demo CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Standalone executable for prim_index_demo.cpp
add_executable(prim_index_demo prim_index_demo.cpp)

# On Windows, set output directory to demo folder
if(WIN32)
    set_target_properties(prim_index_demo PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    )
endif()
