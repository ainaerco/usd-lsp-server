include(GoogleTest)

# Copy fixtures to build dir so tests can find them (working dir = build/tests)
file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/fixtures DESTINATION ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_document test_document.cpp)
target_link_libraries(test_document PRIVATE usd_lsp_core GTest::gtest_main)
target_include_directories(test_document PRIVATE ${CMAKE_SOURCE_DIR}/src)
gtest_discover_tests(test_document WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_symbol test_symbol.cpp)
target_link_libraries(test_symbol PRIVATE usd_lsp_core GTest::gtest_main)
target_include_directories(test_symbol PRIVATE ${CMAKE_SOURCE_DIR}/src)
gtest_discover_tests(test_symbol WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_syntax test_syntax.cpp)
target_link_libraries(test_syntax PRIVATE usd_lsp_core GTest::gtest_main)
target_include_directories(test_syntax PRIVATE ${CMAKE_SOURCE_DIR}/src)
gtest_discover_tests(test_syntax WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_navigation test_navigation.cpp)
target_link_libraries(test_navigation PRIVATE usd_lsp_core GTest::gtest_main)
target_include_directories(test_navigation PRIVATE ${CMAKE_SOURCE_DIR}/src)
gtest_discover_tests(test_navigation WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_debug_connections test_debug_connections.cpp)
target_link_libraries(test_debug_connections PRIVATE usd_lsp_core GTest::gtest_main)
target_include_directories(test_debug_connections PRIVATE ${CMAKE_SOURCE_DIR}/src)
gtest_discover_tests(test_debug_connections WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_hover_shader_docs test_hover_shader_docs.cpp)
target_link_libraries(test_hover_shader_docs PRIVATE usd_lsp_core GTest::gtest_main)
target_include_directories(test_hover_shader_docs PRIVATE ${CMAKE_SOURCE_DIR}/src)
gtest_discover_tests(test_hover_shader_docs WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_text_utils test_text_utils.cpp)
target_link_libraries(test_text_utils PRIVATE usd_lsp_core GTest::gtest_main)
target_include_directories(test_text_utils PRIVATE ${CMAKE_SOURCE_DIR}/src)
gtest_discover_tests(test_text_utils WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_diagnostics test_diagnostics.cpp)
target_link_libraries(test_diagnostics PRIVATE usd_lsp_core GTest::gtest_main)
target_include_directories(test_diagnostics PRIVATE ${CMAKE_SOURCE_DIR}/src)
gtest_discover_tests(test_diagnostics WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_uri_utils test_uri_utils.cpp)
target_link_libraries(test_uri_utils PRIVATE uri_utils GTest::gtest_main)
target_include_directories(test_uri_utils PRIVATE ${CMAKE_SOURCE_DIR}/src)
gtest_discover_tests(test_uri_utils WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_color_provider test_color_provider.cpp)
target_link_libraries(test_color_provider PRIVATE usd_lsp_core GTest::gtest_main)
target_include_directories(test_color_provider PRIVATE ${CMAKE_SOURCE_DIR}/src)
gtest_discover_tests(test_color_provider WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_executable(test_completion test_completion.cpp)
target_link_libraries(test_completion PRIVATE usd_lsp_core GTest::gtest_main)
target_include_directories(test_completion PRIVATE ${CMAKE_SOURCE_DIR}/src)
gtest_discover_tests(test_completion WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

# Adapter tests: stub when USE_OPENUSD=OFF, real when USE_OPENUSD=ON
if(USE_OPENUSD)
    add_executable(test_adapter_usd test_adapter_usd.cpp)
    target_link_libraries(test_adapter_usd PRIVATE usd_adapter GTest::gtest_main)
    target_include_directories(test_adapter_usd PRIVATE ${CMAKE_SOURCE_DIR}/src)
    gtest_discover_tests(test_adapter_usd WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
else()
    add_executable(test_adapter test_adapter.cpp)
    target_link_libraries(test_adapter PRIVATE usd_adapter GTest::gtest_main)
    target_include_directories(test_adapter PRIVATE ${CMAKE_SOURCE_DIR}/src)
    gtest_discover_tests(test_adapter WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endif()
