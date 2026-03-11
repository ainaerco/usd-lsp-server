add_library(usd_lsp_core STATIC document.cpp navigation.cpp symbol.cpp syntax.cpp text_utils.cpp)
target_include_directories(usd_lsp_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(usd_lsp_core PRIVATE tree-sitter-usd)

# JSON for LSP (server only; core stays dependency-free)
include(FetchContent)
FetchContent_Declare(
    json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
)
set(JSON_BuildTests OFF CACHE BOOL "")
FetchContent_MakeAvailable(json)

add_executable(usd-lsp-server main.cpp lsp.cpp)
target_link_libraries(usd-lsp-server PRIVATE usd_lsp_core nlohmann_json::nlohmann_json)
