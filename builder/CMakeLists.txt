cmake_minimum_required(VERSION 3.20)
project(ffx_builder LANGUAGES C CXX)

# Builder core: the game-agnostic pipeline shared by the Android app and the
# desktop CLI (spec §5.0). C++23 for std::expected.
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(FFX_ASAN "Build with AddressSanitizer + UBSan" OFF)
option(FFX_BUILD_TESTS "Build unit tests" ON)

if(FFX_ASAN)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

include(FetchContent)
set(FETCHCONTENT_QUIET ON)

# Mbed TLS (Apache-2.0): SHA-256 now, AES for the SELF decryptor later.
FetchContent_Declare(mbedtls
  URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.2/mbedtls-3.6.2.tar.bz2
  URL_HASH SHA256=8b54fb9bcf4d5a7078028e0520acddefb7900b3e66fec7f7175bb5b7d85ccdca
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(mbedtls)

# nlohmann/json (MIT): manifest and settings files.
FetchContent_Declare(nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
  URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(nlohmann_json)

add_library(ffx_builder STATIC
  src/sha256.cpp
  src/sfo.cpp
  src/manifest.cpp
)
target_include_directories(ffx_builder PUBLIC include)
target_link_libraries(ffx_builder PRIVATE mbedcrypto nlohmann_json::nlohmann_json)
target_compile_options(ffx_builder PRIVATE -Wall -Wextra -Wpedantic)

add_executable(ffx-build cli/main.cpp)
target_link_libraries(ffx-build PRIVATE ffx_builder)
target_compile_options(ffx-build PRIVATE -Wall -Wextra -Wpedantic)

if(FFX_BUILD_TESTS)
  FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
    URL_HASH SHA256=65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)

  enable_testing()
  include(GoogleTest)
  add_executable(ffx_builder_tests
    tests/sha256_test.cpp
    tests/sfo_test.cpp
    tests/manifest_test.cpp
  )
  target_include_directories(ffx_builder_tests PRIVATE tests)
  target_link_libraries(ffx_builder_tests PRIVATE ffx_builder GTest::gtest_main)
  gtest_discover_tests(ffx_builder_tests DISCOVERY_TIMEOUT 60)

  add_executable(ffx_make_fixture tests/make_fixture_main.cpp)
  target_include_directories(ffx_make_fixture PRIVATE tests)
  foreach(case usage sfo manifest)
    add_test(NAME cli.${case}
      COMMAND ${CMAKE_COMMAND}
        -DFFX_BUILD=$<TARGET_FILE:ffx-build>
        -DMAKE_FIXTURE=$<TARGET_FILE:ffx_make_fixture>
        -DWORK=${CMAKE_CURRENT_BINARY_DIR}/cli_work_${case}
        -DCASE=${case}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_test.cmake)
  endforeach()
endif()
