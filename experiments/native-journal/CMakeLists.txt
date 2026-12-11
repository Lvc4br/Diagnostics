cmake_minimum_required(VERSION 3.20)
project(diagnostics_native_journal LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
FetchContent_Declare(sqlite3
  URL https://www.sqlite.org/2024/sqlite-amalgamation-3460100.zip
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_GetProperties(sqlite3)
if(NOT sqlite3_POPULATED)
  FetchContent_Populate(sqlite3)
endif()
add_library(sqlite3 STATIC ${sqlite3_SOURCE_DIR}/sqlite3.c)
target_include_directories(sqlite3 PUBLIC ${sqlite3_SOURCE_DIR})
add_executable(journal_benchmark main.cpp)
target_link_libraries(journal_benchmark PRIVATE sqlite3)
if(MSVC)
  target_compile_options(journal_benchmark PRIVATE /O2 /W4 /permissive-)
else()
  target_compile_options(journal_benchmark PRIVATE -O2 -Wall -Wextra -Wpedantic)
endif()
