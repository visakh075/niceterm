# ==============================================================================
# QtAppTesting.cmake - Standardized Qt 6 Testing Setup
# Part of qt-buildkit
# ==============================================================================

include_guard(GLOBAL)

# Macro: qtapp_enable_testing
# Turns on CMake testing
macro(qtapp_enable_testing)
    enable_testing()
endmacro()

# Function: qtapp_add_test
# Standardizes adding a Qt test target with offscreen environment
function(qtapp_add_test TEST_NAME)
    cmake_parse_arguments(ARG "" "" "SOURCES;LINKS;DEFS;INCLUDES" ${ARGN})

    add_executable(${TEST_NAME} ${ARG_SOURCES})
    
    if(ARG_INCLUDES)
        target_include_directories(${TEST_NAME} PRIVATE ${ARG_INCLUDES})
    endif()
    target_include_directories(${TEST_NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

    target_link_libraries(${TEST_NAME} PRIVATE ${ARG_LINKS} Qt6::Test)

    if(ARG_DEFS)
        target_compile_definitions(${TEST_NAME} PRIVATE ${ARG_DEFS})
    endif()

    add_test(NAME ${TEST_NAME} COMMAND ${TEST_NAME})
    set_tests_properties(${TEST_NAME} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()
