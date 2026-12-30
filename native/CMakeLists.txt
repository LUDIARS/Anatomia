# Anatomia の C++ 版。いまあるのは dots の実装 (feat/cpp23-pr-review-input、f2381c9) から移した
# ハッシュと Merkle、その正解データだけ。土台 (preset、Lapilli、Lorica、AIFormat の baseline) は
# 担当 01 が作り、このファイルは以後その担当だけが触る (spec/tasks/cpp-migration/01-foundation.md)。
cmake_minimum_required(VERSION 3.24)
project(anatomia_native LANGUAGES CXX)

if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  message(FATAL_ERROR "Anatomia native は clang だけでビルドする (spec/plan/cpp-migration.md「決まったこと」1)")
endif()

find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)

add_library(anatomia_dag STATIC src/dag/hash.cpp src/dag/merkle.cpp)
target_compile_features(anatomia_dag PUBLIC cxx_std_23)
set_target_properties(anatomia_dag PROPERTIES CXX_EXTENSIONS OFF)
target_compile_options(anatomia_dag PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(anatomia_dag PRIVATE OpenSSL::Crypto)

include(CTest)
if(BUILD_TESTING)
  add_executable(test_expected tests/common/test_expected.cpp)
  target_compile_features(test_expected PRIVATE cxx_std_23)
  add_test(NAME common.expected COMMAND test_expected)

  add_executable(test_hash tests/dag/test_hash.cpp)
  target_link_libraries(test_hash PRIVATE anatomia_dag)
  add_test(NAME dag.hash COMMAND test_hash)

  add_executable(test_merkle tests/dag/test_merkle.cpp)
  target_link_libraries(test_merkle PRIVATE anatomia_dag)
  add_test(NAME dag.merkle COMMAND test_merkle "${CMAKE_CURRENT_SOURCE_DIR}/tests/ref-dag/merkle.golden")
endif()
