cmake_minimum_required(VERSION 3.16)
project(obscura VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

if(MSVC)
  add_compile_options(/W4)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(Threads REQUIRED)

add_library(obscura_core STATIC src/board.cpp src/eval.cpp src/search.cpp)
target_include_directories(obscura_core PUBLIC src)
set_target_properties(obscura_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# UCI engine binary
add_executable(obscura src/uci.cpp)
target_link_libraries(obscura PRIVATE obscura_core Threads::Threads)

# Shared library with a C ABI, used by the Python bindings
add_library(obscura_c SHARED src/capi.cpp)
target_include_directories(obscura_c PUBLIC include)
target_link_libraries(obscura_c PRIVATE obscura_core)
set_target_properties(obscura_c PROPERTIES CXX_VISIBILITY_PRESET hidden PREFIX "lib")

enable_testing()
add_executable(engine_tests tests/engine_tests.cpp)
target_link_libraries(engine_tests PRIVATE obscura_core)
add_test(NAME engine_tests COMMAND engine_tests)
