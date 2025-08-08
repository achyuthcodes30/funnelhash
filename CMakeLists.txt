cmake_minimum_required(VERSION 3.15)
project(funnelhash LANGUAGES CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_library(funnelhash INTERFACE)
target_include_directories(funnelhash INTERFACE include)
target_compile_features(funnelhash INTERFACE cxx_std_23)

enable_testing()
add_subdirectory(tests)

