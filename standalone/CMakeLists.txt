cmake_minimum_required(VERSION 3.16)
project(niceterm_cli VERSION 1.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(OpenSSL REQUIRED)

add_executable(niceterm-cli main.cpp)
target_link_libraries(niceterm-cli PRIVATE OpenSSL::Crypto)
if(NOT ANDROID)
    target_link_libraries(niceterm-cli PRIVATE util)
endif()

enable_testing()
add_executable(test_standalone_component test_standalone_component.cpp)
target_link_libraries(test_standalone_component PRIVATE OpenSSL::Crypto)
add_test(NAME test_standalone_component COMMAND test_standalone_component)
