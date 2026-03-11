add_library(usd_lsp_core STATIC document.cpp symbol.cpp syntax.cpp text_utils.cpp)
target_include_directories(usd_lsp_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(usd_lsp_core PRIVATE tree-sitter-usd)

add_executable(usd-lsp-server main.cpp)
target_link_libraries(usd-lsp-server PRIVATE usd_lsp_core)
