cmake_minimum_required(VERSION 3.16)
project(diagnostics_runtime LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(diagnostics_runtime SHARED src/runtime.cpp)
target_include_directories(diagnostics_runtime PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../include)
target_compile_definitions(diagnostics_runtime PRIVATE DIAG_BUILDING_RUNTIME)
find_package(Threads REQUIRED)
target_link_libraries(diagnostics_runtime PRIVATE Threads::Threads)
if(MSVC)
  target_compile_options(diagnostics_runtime PRIVATE /W4 /permissive-)
else()
  target_compile_options(diagnostics_runtime PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(diag_inspect tools/diag_inspect.cpp)
target_compile_options(diag_inspect PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/W4> $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall;-Wextra;-Wpedantic>)

add_executable(runtime_smoke examples/runtime_smoke.c)
target_include_directories(runtime_smoke PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../include)
target_link_libraries(runtime_smoke PRIVATE diagnostics_runtime)

enable_testing()
add_test(NAME runtime_smoke COMMAND runtime_smoke ${CMAKE_CURRENT_BINARY_DIR}/runtime-smoke-data)
