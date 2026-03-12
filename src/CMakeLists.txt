# OpenUSD adapter: stub (no USD) or real (pxr). Only one implementation is built.
# USE_OPENUSD is defined in cmake/Options.cmake (included from root).
if(USE_OPENUSD)
    find_package(pxr CONFIG REQUIRED)
    add_library(usd_adapter STATIC adapter_usd.cpp)
    target_include_directories(usd_adapter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
    # OpenUSD/vcpkg export: prefer monolithic pxr::usd_ms, else component targets (names vary by build).
    # SdrRegistry (UsdShade) is in sdr when using component build.
    if(TARGET pxr::usd_ms)
        target_link_libraries(usd_adapter PRIVATE pxr::usd_ms)
    elseif(TARGET pxr::usd)
        target_link_libraries(usd_adapter PRIVATE pxr::usd pxr::ar)
        if(TARGET pxr::sdr)
            target_link_libraries(usd_adapter PRIVATE pxr::sdr)
        endif()
    elseif(TARGET usd)
        target_link_libraries(usd_adapter PRIVATE usd ar)
        if(TARGET sdr)
            target_link_libraries(usd_adapter PRIVATE sdr)
        endif()
    else()
        message(FATAL_ERROR "USE_OPENUSD=ON but no known pxr target found (pxr::usd_ms, pxr::usd, or usd). Set PXR_DIR or use vcpkg usd port.")
    endif()
else()
    add_library(usd_adapter STATIC adapter_stub.cpp)
    target_include_directories(usd_adapter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
endif()

add_library(usd_lsp_core STATIC document.cpp navigation.cpp symbol.cpp syntax.cpp text_utils.cpp)
target_include_directories(usd_lsp_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(usd_lsp_core PRIVATE tree-sitter-usd usd_adapter)

# JSON for LSP (server only; core stays dependency-free)
include(FetchContent)
FetchContent_Declare(
    json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
)
set(JSON_BuildTests OFF CACHE BOOL "")
FetchContent_MakeAvailable(json)

add_library(uri_utils STATIC uri_utils.cpp)
target_include_directories(uri_utils PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(usd-lsp-server main.cpp lsp.cpp)
target_link_libraries(usd-lsp-server PRIVATE usd_lsp_core uri_utils nlohmann_json::nlohmann_json)
