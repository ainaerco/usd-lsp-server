# Tree-sitter core and tree-sitter-usd (no CMake in upstream; we build from source layout)

include(FetchContent)

FetchContent_Declare(
    tree-sitter
    GIT_REPOSITORY https://github.com/tree-sitter/tree-sitter.git
    GIT_TAG v0.22.5
)
FetchContent_Declare(
    tree-sitter-usd
    GIT_REPOSITORY https://github.com/ColinKennedy/tree-sitter-usd.git
    GIT_TAG v0.6.0
)

FetchContent_MakeAvailable(tree-sitter)
FetchContent_MakeAvailable(tree-sitter-usd)

# Tree-sitter core: C library from lib/src.
# - Exclude lib.c to avoid LNK2005 on MSVC: lib.c re-exports the same symbols as
#   parser.c, tree.c, node.c, etc., and MSVC treats duplicate definitions as errors.
# - wasm_store.c is required: parser.c and language.c reference ts_wasm_* and
#   ts_language_is_wasm; without it we get LNK2019 on MSVC.
file(GLOB TREE_SITTER_SRCS "${tree-sitter_SOURCE_DIR}/lib/src/*.c")
list(FILTER TREE_SITTER_SRCS EXCLUDE REGEX "lib\\.c$")

add_library(tree-sitter-core STATIC ${TREE_SITTER_SRCS})
target_include_directories(tree-sitter-core PUBLIC "${tree-sitter_SOURCE_DIR}/lib/include")
set_target_properties(tree-sitter-core PROPERTIES C_STANDARD 11)

# Tree-sitter-usd: pre-generated parser only
add_library(tree-sitter-usd STATIC "${tree-sitter-usd_SOURCE_DIR}/src/parser.c")
target_include_directories(tree-sitter-usd
    PUBLIC
        "${tree-sitter-usd_SOURCE_DIR}/src"
        "${tree-sitter_SOURCE_DIR}/lib/include"
)
target_link_libraries(tree-sitter-usd PUBLIC tree-sitter-core)
set_target_properties(tree-sitter-usd PROPERTIES C_STANDARD 11)
