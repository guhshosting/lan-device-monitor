cmake_minimum_required(VERSION 3.16)
project(lan-device-monitor VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(LDM_ENABLE_WERROR "Treat warnings as errors" OFF)

add_library(ldm_core
  src/cli/cli.cpp
  src/network/network.cpp
  src/discovery/discovery.cpp
  src/devices/devices.cpp
  src/history/history.cpp
  src/analysis/analysis.cpp
  src/output/output.cpp)
target_include_directories(ldm_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(ldm_core PRIVATE -Wall -Wextra -Wpedantic)
if(LDM_ENABLE_WERROR)
  target_compile_options(ldm_core PRIVATE -Werror)
endif()

add_executable(lan-device-monitor src/main.cpp)
target_link_libraries(lan-device-monitor PRIVATE ldm_core)
target_compile_options(lan-device-monitor PRIVATE -Wall -Wextra -Wpedantic)

install(TARGETS lan-device-monitor RUNTIME DESTINATION bin)
install(FILES man/lan-device-monitor.1 DESTINATION share/man/man1)

include(CTest)
if(BUILD_TESTING)
  add_executable(ldm_unit_tests tests/unit_tests.cpp)
  target_link_libraries(ldm_unit_tests PRIVATE ldm_core)
  target_compile_options(ldm_unit_tests PRIVATE -Wall -Wextra -Wpedantic)
  add_test(NAME unit COMMAND ldm_unit_tests)
  add_test(NAME cli_integration COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/integration.sh $<TARGET_FILE:lan-device-monitor> ${CMAKE_CURRENT_BINARY_DIR})
endif()
