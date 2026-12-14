cmake_minimum_required(VERSION 3.16)
project(diagnostics_runtime LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
  # Keep the portable beta independent of a separately installed VC runtime.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

add_library(diagnostics_runtime SHARED src/runtime.cpp)
add_library(Diagnostics::Runtime ALIAS diagnostics_runtime)
set_target_properties(diagnostics_runtime PROPERTIES EXPORT_NAME Runtime)
target_include_directories(diagnostics_runtime
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_definitions(diagnostics_runtime PRIVATE DIAG_BUILDING_RUNTIME)
find_package(Threads REQUIRED)
target_link_libraries(diagnostics_runtime PRIVATE Threads::Threads)
if(WIN32)
  target_link_libraries(diagnostics_runtime PRIVATE ole32)
endif()
if(MSVC)
  target_compile_options(diagnostics_runtime PRIVATE /W4 /permissive-)
else()
  target_compile_options(diagnostics_runtime PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(diag_inspect tools/diag_inspect.cpp)
if(MSVC)
  target_compile_options(diag_inspect PRIVATE /W4 /permissive-)
else()
  target_compile_options(diag_inspect PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(runtime_smoke examples/runtime_smoke.c)
target_include_directories(runtime_smoke PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../include)
target_link_libraries(runtime_smoke PRIVATE diagnostics_runtime)
if(UNIX)
  set_target_properties(runtime_smoke PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
endif()

install(TARGETS diagnostics_runtime
  EXPORT DiagnosticsRuntimeTargets
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(TARGETS runtime_smoke diag_inspect
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(EXPORT DiagnosticsRuntimeTargets
  FILE DiagnosticsRuntimeTargets.cmake
  NAMESPACE Diagnostics::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/DiagnosticsRuntime)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/../include/diagnostics/diagnostics.h
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/diagnostics)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/README_PORTABLE.md
  DESTINATION .)

configure_package_config_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/../cmake/DiagnosticsRuntimeConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/DiagnosticsRuntimeConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/DiagnosticsRuntime)
write_basic_package_version_file(
  ${CMAKE_CURRENT_BINARY_DIR}/DiagnosticsRuntimeConfigVersion.cmake
  VERSION 0.1.0
  COMPATIBILITY SameMajorVersion)
install(FILES
  ${CMAKE_CURRENT_BINARY_DIR}/DiagnosticsRuntimeConfig.cmake
  ${CMAKE_CURRENT_BINARY_DIR}/DiagnosticsRuntimeConfigVersion.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/DiagnosticsRuntime)

set(CPACK_PACKAGE_NAME "Diagnostics-Runtime")
set(CPACK_PACKAGE_VENDOR "Lvc4br")
set(CPACK_PACKAGE_VERSION "0.1.0-experimental")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Local experimental Diagnostics Runtime SDK")
set(CPACK_GENERATOR "ZIP")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
include(CPack)

if(WIN32)
  # Isolated CNG-backed primitives; not yet wired into the v2 IPC protocol.
  # This target is a security experiment and is not installed in the consumer SDK.
  add_library(diagnostics_ipc_crypto STATIC
    ../supervisor/src/ipc_crypto.cpp
    ../supervisor/src/supervisor_bootstrap.cpp)
  target_compile_definitions(diagnostics_ipc_crypto PRIVATE _WIN32_WINNT=0x0601 WINVER=0x0601)
  target_compile_options(diagnostics_ipc_crypto PRIVATE /W4 /permissive-)
  target_link_libraries(diagnostics_ipc_crypto PUBLIC bcrypt advapi32)
  add_executable(ipc_crypto_tests ../supervisor/tests/ipc_crypto_tests.cpp)
  target_include_directories(ipc_crypto_tests PRIVATE ../supervisor/src)
  target_link_libraries(ipc_crypto_tests PRIVATE diagnostics_ipc_crypto)
  target_compile_options(ipc_crypto_tests PRIVATE /W4 /permissive-)
  add_test(NAME ipc_crypto_known_answer_tests COMMAND ipc_crypto_tests)

  add_executable(bootstrap_handoff_smoke ../supervisor/tests/bootstrap_handoff_smoke.cpp)
  target_include_directories(bootstrap_handoff_smoke PRIVATE ../supervisor/src)
  target_link_libraries(bootstrap_handoff_smoke PRIVATE diagnostics_ipc_crypto)
  target_compile_definitions(bootstrap_handoff_smoke PRIVATE _WIN32_WINNT=0x0601 WINVER=0x0601)
  target_compile_options(bootstrap_handoff_smoke PRIVATE /W4 /permissive-)
  add_test(NAME supervisor_secret_handoff_smoke COMMAND bootstrap_handoff_smoke)

  add_executable(diagnostics_supervisor ../supervisor/src/supervisor.cpp)
  target_compile_definitions(diagnostics_supervisor PRIVATE _WIN32_WINNT=0x0601 WINVER=0x0601)
  target_compile_options(diagnostics_supervisor PRIVATE /W4 /permissive-)
  target_link_libraries(diagnostics_supervisor PRIVATE advapi32)
  install(TARGETS diagnostics_supervisor RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/../supervisor/README.md
    ${CMAKE_CURRENT_SOURCE_DIR}/../docs/RUNTIME_SUPERVISOR_BRIDGE.md
    DESTINATION share/Diagnostics)

  add_executable(supervisor_smoke ../supervisor/tests/supervisor_smoke.cpp)
  target_compile_options(supervisor_smoke PRIVATE /W4 /permissive-)
  add_test(NAME supervisor_named_pipe_smoke
    COMMAND supervisor_smoke $<TARGET_FILE:diagnostics_supervisor>
            ${CMAKE_CURRENT_BINARY_DIR}/supervisor-smoke-data)
  add_executable(runtime_supervisor_smoke ../supervisor/tests/runtime_supervisor_smoke.cpp)
  target_include_directories(runtime_supervisor_smoke PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../include)
  target_link_libraries(runtime_supervisor_smoke PRIVATE diagnostics_runtime)
  target_compile_options(runtime_supervisor_smoke PRIVATE /W4 /permissive-)
  add_test(NAME runtime_to_supervisor_end_to_end
    COMMAND runtime_supervisor_smoke $<TARGET_FILE:diagnostics_supervisor>
            ${CMAKE_CURRENT_BINARY_DIR}/runtime-supervisor-smoke-data)
endif()

enable_testing()
add_test(NAME runtime_smoke COMMAND runtime_smoke ${CMAKE_CURRENT_BINARY_DIR}/runtime-smoke-data)
