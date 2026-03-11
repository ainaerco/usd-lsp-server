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
