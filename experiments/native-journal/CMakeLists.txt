cmake_minimum_required(VERSION 3.16)
project(diagnostics_native_journal LANGUAGES CXX)

find_package(SQLite3 REQUIRED)
find_package(Threads REQUIRED)

add_executable(native_journal_benchmark src/native_journal_benchmark.cpp)
target_compile_features(native_journal_benchmark PRIVATE cxx_std_17)
target_link_libraries(native_journal_benchmark PRIVATE Threads::Threads)

if(TARGET SQLite3::SQLite3)
  target_link_libraries(native_journal_benchmark PRIVATE SQLite3::SQLite3)
else()
  target_link_libraries(native_journal_benchmark PRIVATE SQLite::SQLite3)
endif()

if(MSVC)
  target_compile_options(native_journal_benchmark PRIVATE /W4 /permissive-)
else()
  target_compile_options(native_journal_benchmark PRIVATE -Wall -Wextra -Wpedantic)
endif()
