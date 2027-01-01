# Host build of the MCP client's protocol helpers (lib/mcp_client/mcp_protocol)
# for unit tests and libFuzzer targets, and of the rest of the firmware for its host tests. cJSON is pinned to v1.7.15, the
# version ESP-IDF v4.4.5 (espressif32@5.4.0) ships.
#   cmake -S host -B build-host -DCMAKE_CXX_COMPILER=clang++ -DMCP_SANITIZE=ON
#   cmake --build build-host && ctest --test-dir build-host --output-on-failure
#   cmake -S host -B build-fuzz -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DMCP_FUZZ=ON
#   cmake -S host -B build-cov -DCMAKE_CXX_COMPILER=g++ -DMCP_COVERAGE=ON   (gcov data for gcovr)
cmake_minimum_required(VERSION 3.16)
project(mcp_client_host C CXX)

# C++11: what ESP-IDF v4.4 compiles the firmware with, so the host build proves the library still fits it.
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MCP_SANITIZE "Build with AddressSanitizer and UBSan" OFF)
option(MCP_FUZZ "Build libFuzzer targets (clang only)" OFF)
option(MCP_COVERAGE "Build the protocol library and tests with gcov line coverage (gcc)" OFF)

include(FetchContent)
FetchContent_Declare(cjson
  GIT_REPOSITORY https://github.com/DaveGamble/cJSON.git
  GIT_TAG d348621ca93571343a56862df7de4ff3bc9b5667 # v1.7.15
  GIT_SHALLOW FALSE)
FetchContent_GetProperties(cjson)
if(NOT cjson_POPULATED)
  FetchContent_Populate(cjson)
endif()

set(LIB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../lib/mcp_client)
set(FUZZ_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../fuzz)

if(MCP_SANITIZE OR MCP_FUZZ)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined -fno-sanitize-recover=all)
endif()
if(MCP_FUZZ)
  add_compile_options(-fsanitize=fuzzer-no-link)
endif()

add_library(cjson STATIC ${cjson_SOURCE_DIR}/cJSON.c)
target_include_directories(cjson PUBLIC ${cjson_SOURCE_DIR})

add_library(mcp_protocol STATIC ${LIB_DIR}/mcp_protocol.cpp)
target_include_directories(mcp_protocol PUBLIC ${LIB_DIR})
target_compile_options(mcp_protocol PRIVATE -Wall -Wextra -Werror -g)
target_link_libraries(mcp_protocol PUBLIC cjson)
if(MCP_COVERAGE)
  target_compile_options(mcp_protocol PRIVATE --coverage -O0)
  target_link_options(mcp_protocol PUBLIC --coverage)
endif()

enable_testing()
add_executable(protocol_tests test_protocol.cpp)
# The library is C++11-compatible firmware code; tests and fuzz targets are host-only C++23.
set_target_properties(protocol_tests PROPERTIES CXX_STANDARD 23)
target_compile_options(protocol_tests PRIVATE -Wall -Wextra -Werror -g)
target_link_libraries(protocol_tests PRIVATE mcp_protocol)
add_test(NAME protocol_tests COMMAND protocol_tests)
if(MCP_COVERAGE)
  target_compile_options(protocol_tests PRIVATE --coverage -O0)
endif()

# The rest of the firmware (src/, lib/cpp_tools, lib/mcp_client) built against host stand-ins for the
# ESP-IDF APIs it calls (fake_idf/include), with a simulated MFRC522 reader and cards (fake_idf/mfrc522_sim).
# The stand-ins exist only in this test build; the firmware itself is compiled unchanged.
set(FW_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)
add_library(firmware_host STATIC
  ${FW_DIR}/src/mcp_api.cpp
  ${FW_DIR}/src/mcp_config.cpp
  ${FW_DIR}/src/wifi_client_main.cpp
  ${FW_DIR}/lib/cpp_tools/GeneralUtils.cpp
  ${FW_DIR}/lib/cpp_tools/GPIO.cpp
  ${FW_DIR}/lib/cpp_tools/MFRC522.cpp
  ${FW_DIR}/lib/cpp_tools/MRFC522Debug.cpp
  ${FW_DIR}/lib/cpp_tools/SPI.cpp
  ${FW_DIR}/lib/mcp_client/light.cpp
  ${FW_DIR}/lib/mcp_client/reader.cpp
  ${FW_DIR}/lib/mcp_client/switch.cpp)
# ESP-IDF v4.4 compiles the firmware as gnu++11.
set_target_properties(firmware_host PROPERTIES CXX_EXTENSIONS ON)
target_include_directories(firmware_host PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/fake_idf/include
  ${CMAKE_CURRENT_SOURCE_DIR}/fake_idf
  ${FW_DIR}/src
  ${FW_DIR}/lib/cpp_tools
  ${FW_DIR}/lib/mcp_client)
target_compile_options(firmware_host PRIVATE -g)
target_link_libraries(firmware_host PUBLIC mcp_protocol)
if(MCP_COVERAGE)
  target_compile_options(firmware_host PRIVATE --coverage -O0)
  target_link_options(firmware_host PUBLIC --coverage)
endif()

add_executable(firmware_tests
  test_firmware.cpp
  test_mfrc522.cpp
  test_general_utils.cpp
  test_client.cpp
  test_fake_idf.cpp
  fake_idf/fake_idf.cpp
  fake_idf/mfrc522_sim.cpp)
set_target_properties(firmware_tests PROPERTIES CXX_STANDARD 23)
target_compile_options(firmware_tests PRIVATE -Wall -Wextra -Werror -g)
target_link_libraries(firmware_tests PRIVATE firmware_host)
add_test(NAME firmware_tests COMMAND firmware_tests)
if(MCP_COVERAGE)
  target_compile_options(firmware_tests PRIVATE --coverage -O0)
endif()

if(MCP_FUZZ)
  foreach(target fuzz_verify_response fuzz_urls fuzz_uid_format)
    add_executable(${target} ${FUZZ_DIR}/${target}.cpp)
    set_target_properties(${target} PROPERTIES CXX_STANDARD 23)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Werror -g -fsanitize=fuzzer)
    target_link_options(${target} PRIVATE -fsanitize=fuzzer)
    target_link_libraries(${target} PRIVATE mcp_protocol)
  endforeach()
else()
  # Without libFuzzer, each target is linked with fuzz/replay_main.cpp and replays its seed corpus
  # as a test, so the seeds and the targets' oracles are checked (and measured) on every host build.
  foreach(target fuzz_verify_response fuzz_urls fuzz_uid_format)
    add_executable(${target}_replay ${FUZZ_DIR}/${target}.cpp ${FUZZ_DIR}/replay_main.cpp)
    set_target_properties(${target}_replay PROPERTIES CXX_STANDARD 23)
    target_compile_options(${target}_replay PRIVATE -Wall -Wextra -Werror -g)
    target_link_libraries(${target}_replay PRIVATE mcp_protocol)
    if(MCP_COVERAGE)
      target_compile_options(${target}_replay PRIVATE --coverage -O0)
    endif()
    add_test(NAME ${target}_seeds COMMAND ${target}_replay ${FUZZ_DIR}/corpus/${target})
  endforeach()
endif()
