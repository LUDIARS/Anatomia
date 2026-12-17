cmake_minimum_required(VERSION 3.22)
project(anatomia_native LANGUAGES CXX)
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
add_library(anatomia_dag STATIC dag/hash.cpp dag/merkle.cpp dag/normalize.cpp dag/signature.cpp)
target_compile_features(anatomia_dag PUBLIC cxx_std_23)
target_link_libraries(anatomia_dag PRIVATE OpenSSL::Crypto)

add_library(anatomia_scene_read STATIC knowledge/scene_read.cpp knowledge/scene_replay.cpp)
target_link_libraries(anatomia_scene_read PUBLIC anatomia_dag)

add_library(anatomia_card_read STATIC cache/card.cpp cache/duplication.cpp cache/membership.cpp)
target_link_libraries(anatomia_card_read PRIVATE OpenSSL::Crypto)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(anatomia_card_read PRIVATE -ffp-contract=off)
endif()
target_link_libraries(anatomia_card_read PUBLIC anatomia_dag)

include(CTest)
option(ANATOMIA_ISOLATED_CACHE_STATS "Build isolated Linux cache-stats CLI" OFF)
if(ANATOMIA_ISOLATED_CACHE_STATS)
  if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "Isolated cache-stats requires Linux file watches")
  endif()
  add_executable(anatomia_cache_stats cache/stats.cpp)
  target_compile_features(anatomia_cache_stats PRIVATE cxx_std_23)
  target_link_libraries(anatomia_cache_stats PRIVATE OpenSSL::Crypto)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(anatomia_cache_stats PRIVATE -ffp-contract=off)
  endif()
  if(BUILD_TESTING)
    add_test(NAME cache.stats COMMAND "${CMAKE_COMMAND}" -E env PATH=/usr/bin:/bin
      python3 "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/stats.py"
      $<TARGET_FILE:anatomia_cache_stats> "${CMAKE_CURRENT_BINARY_DIR}")
  endif()
endif()

set(ANATOMIA_TS_ROOT "" CACHE PATH "Verified runtime/ and cpp/ source roots (optional)")
option(ANATOMIA_TYPESCRIPT "Enable verified TypeScript grammar for isolated repository comparison" OFF)
option(ANATOMIA_TSX "Enable verified TSX and JSX inputs with TypeScript" OFF)
if(ANATOMIA_TSX AND NOT ANATOMIA_TYPESCRIPT)
  message(FATAL_ERROR "ANATOMIA_TSX requires ANATOMIA_TYPESCRIPT")
endif()
if(ANATOMIA_TYPESCRIPT AND NOT ANATOMIA_TS_ROOT)
  message(FATAL_ERROR "ANATOMIA_TYPESCRIPT requires ANATOMIA_TS_ROOT")
endif()
if(ANATOMIA_TS_ROOT)
  include(parser.cmake)
  add_library(anatomia_git_verify STATIC cache/git_verify.cpp)
  target_link_libraries(anatomia_git_verify PUBLIC anatomia_card_read anatomia_source)
endif()
option(ANATOMIA_ISOLATED_VERIFY_MCP "Build isolated Linux Git verify stdio reader" OFF)
if(ANATOMIA_ISOLATED_VERIFY_MCP)
  if(NOT TARGET anatomia_git_verify OR NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "Isolated verify requires Linux and the pinned ANATOMIA_TS_ROOT")
  endif()
  add_executable(anatomia_verify_mcp mcp/main.cpp mcp/isolated.cpp knowledge/scene_mcp.cpp)
  target_link_libraries(anatomia_verify_mcp PRIVATE anatomia_git_verify anatomia_scene_read)
endif()
if(BUILD_TESTING)
  if(TARGET anatomia_typescript)
    add_executable(verify_mcp_fixture knowledge/scene_mcp.cpp cache/__tests__/verify_mcp.cpp)
    target_link_libraries(verify_mcp_fixture PRIVATE anatomia_scene_read anatomia_card_read
      anatomia_typescript anatomia_git_verify)
    add_test(NAME cache.verify_mcp COMMAND /bin/bash
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/verify.sh" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_cosine COMMAND /bin/bash
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/cosine.sh" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_target COMMAND /bin/bash
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/target.sh" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_membership COMMAND /bin/bash
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/membership.sh" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_subtree COMMAND /bin/bash
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/subtree.sh" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_hunks COMMAND /bin/bash
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/hunks.sh" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_delta COMMAND /bin/bash
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/delta.sh" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_mixed COMMAND /bin/bash
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/mixed.sh" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_multi COMMAND /bin/bash
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/multi.sh" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_git COMMAND /bin/bash
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/git.sh" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_all COMMAND /bin/bash
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/all.sh" $<TARGET_FILE:verify_mcp_fixture>)
  endif()
  add_executable(domains_test cache/__tests__/domains.cpp)
  target_link_libraries(domains_test PRIVATE anatomia_card_read)
  add_test(NAME cache.verify_domains COMMAND domains_test
    "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/domains.golden")
  add_executable(card_read_test cache/__tests__/card.cpp)
  target_link_libraries(card_read_test PRIVATE anatomia_card_read)
  add_executable(card_read_probe cache/__tests__/probe.cpp)
  target_link_libraries(card_read_probe PRIVATE anatomia_card_read)
  add_test(NAME cache.card_read COMMAND card_read_test
    "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/card.golden")
  add_executable(scene_read_test knowledge/__tests__/scene_read.cpp)
  target_link_libraries(scene_read_test PRIVATE anatomia_scene_read)
  add_test(NAME knowledge.scene_read COMMAND scene_read_test)
  add_executable(scene_mcp_fixture knowledge/scene_mcp.cpp knowledge/__tests__/scene_mcp.cpp)
  target_link_libraries(scene_mcp_fixture PRIVATE anatomia_scene_read)
  add_test(NAME knowledge.scene_mcp COMMAND /bin/bash
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/mcp.sh" $<TARGET_FILE:scene_mcp_fixture>)
  add_executable(scene_current_test knowledge/__tests__/scene_current.cpp)
  target_link_libraries(scene_current_test PRIVATE anatomia_scene_read)
  add_test(NAME knowledge.scene_current COMMAND scene_current_test)
  add_executable(scene_replay_test knowledge/__tests__/scene_replay.cpp)
  target_link_libraries(scene_replay_test PRIVATE anatomia_scene_read)
  if(TARGET anatomia_typescript)
    target_link_libraries(scene_replay_test PRIVATE anatomia_typescript)
    target_compile_definitions(scene_replay_test PRIVATE TEST_TS_REVISIONS)
  endif()
  add_test(NAME knowledge.scene_replay COMMAND scene_replay_test)
  set(tests "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__")
  add_executable(anchor_probe "${tests}/probe.cpp")
  target_link_libraries(anchor_probe PRIVATE anatomia_dag)
  add_test(NAME dag.contract COMMAND anchor_probe)
  add_executable(merkle_test "${tests}/merkle.cpp")
  target_link_libraries(merkle_test PRIVATE anatomia_dag)
  add_test(NAME dag.merkle COMMAND merkle_test "${tests}/merkle.golden")

  add_executable(normalize_test "${tests}/normalize.cpp")
  target_link_libraries(normalize_test PRIVATE anatomia_dag)
  add_test(NAME dag.normalize COMMAND normalize_test "${tests}/normalize.golden")

  add_executable(signature_test "${tests}/signature.cpp")
  target_link_libraries(signature_test PRIVATE anatomia_dag)
  add_test(NAME dag.signature COMMAND signature_test "${tests}/signature.golden")

  option(ANATOMIA_NODE_PARITY "Compare against the built Node implementation" ON)
  if(NOT ANATOMIA_NODE_PARITY)
    return()
  endif()
  find_program(NODE_EXECUTABLE node REQUIRED)
  if(TARGET verify_mcp_fixture)
    add_test(NAME cache.verify_oracle COMMAND "${NODE_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/verify-fixture.mjs" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_cosine_oracle COMMAND "${NODE_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/cosine-fixture.mjs" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_target_oracle COMMAND "${NODE_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/target-fixture.mjs" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_membership_oracle COMMAND "${NODE_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/membership-fixture.mjs" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_subtree_oracle COMMAND "${NODE_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/subtree-fixture.mjs" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_hunks_oracle COMMAND "${NODE_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/hunks-fixture.mjs" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_delta_oracle COMMAND "${NODE_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/hunks-fixture.mjs" $<TARGET_FILE:verify_mcp_fixture> delta)
    add_test(NAME cache.verify_mixed_oracle COMMAND "${NODE_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/hunks-fixture.mjs" $<TARGET_FILE:verify_mcp_fixture> mixed)
    add_test(NAME cache.verify_multi_oracle COMMAND "${NODE_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/multi-fixture.mjs" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_git_oracle COMMAND "${NODE_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/git-fixture.mjs" $<TARGET_FILE:verify_mcp_fixture>)
    add_test(NAME cache.verify_all_oracle COMMAND "${NODE_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/all-fixture.mjs" $<TARGET_FILE:verify_mcp_fixture>)
  endif()
  add_test(NAME cache.verify_domains_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/domains-fixture.mjs")
  add_test(NAME cache.card_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/cache/__tests__/card-fixture.mjs" $<TARGET_FILE:card_read_probe>)
  add_test(NAME knowledge.lines_cli_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/direct-cli.mjs" $<TARGET_FILE:scene_mcp_fixture> --lines)
  add_test(NAME knowledge.files_cli_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/direct-cli.mjs" $<TARGET_FILE:scene_mcp_fixture> --files)
  add_test(NAME knowledge.unicode_cli_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/direct-cli.mjs" $<TARGET_FILE:scene_mcp_fixture> --unicode)
  add_test(NAME knowledge.named_cli_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/direct-cli.mjs" $<TARGET_FILE:scene_mcp_fixture> --names)
  add_test(NAME knowledge.direct_cli_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/direct-cli.mjs" $<TARGET_FILE:scene_mcp_fixture>)
  add_test(NAME knowledge.code_cli_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/code-cli.mjs" $<TARGET_FILE:scene_mcp_fixture>)
  add_test(NAME knowledge.plan_cli_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/plan-cli.mjs" $<TARGET_FILE:scene_mcp_fixture>)
  add_test(NAME knowledge.scenes_cli_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/scenes-cli.mjs" $<TARGET_FILE:scene_mcp_fixture>)
  add_test(NAME knowledge.status_cli_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/knowledge-cli.mjs" $<TARGET_FILE:scene_mcp_fixture>)
  add_test(NAME knowledge.scene_annotations_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/annotations-fixture.mjs" $<TARGET_FILE:scene_mcp_fixture>)
  add_test(NAME knowledge.migration_plan_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/plan-fixture.mjs" $<TARGET_FILE:scene_mcp_fixture>)
  add_test(NAME knowledge.scene_stale_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/stale-fixture.mjs" $<TARGET_FILE:scene_mcp_fixture>)
  add_test(NAME knowledge.scene_recovery_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/recovery-fixture.mjs" $<TARGET_FILE:scene_mcp_fixture>)
  add_test(NAME knowledge.scene_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/scene-fixture.mjs")
  add_test(NAME knowledge.scene_replay_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/replay-fixture.mjs")
  add_test(NAME knowledge.scene_chain_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/chain-fixture.mjs")
  add_test(NAME knowledge.scene_revision_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/revision-fixture.mjs")
  add_test(NAME knowledge.scene_mcp_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/mcp-fixture.mjs" $<TARGET_FILE:scene_mcp_fixture>)
  add_test(NAME knowledge.scene_current_oracle COMMAND "${NODE_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/knowledge/__tests__/current-fixture.mjs" $<TARGET_FILE:scene_current_test>)
  add_test(NAME dag.oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/golden.mjs")
  add_test(NAME dag.normalize_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/normalize.mjs")
  add_test(NAME dag.signature_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/signature.mjs")
  add_test(NAME dag.unit_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/unit.mjs")
  if(TARGET anatomia_ts_repo)
    add_test(NAME dag.defaults_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --defaults)
    add_test(NAME dag.rests_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --rests)
    add_test(NAME dag.flow_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --flow)
    add_test(NAME dag.loops_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --loops)
    add_test(NAME dag.constructors_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --constructors)
    add_test(NAME dag.literals_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --literals)
    add_test(NAME dag.values_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --values)
    add_test(NAME dag.records_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --records)
    add_test(NAME dag.regexes_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --regexes)
    add_test(NAME dag.members_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --members)
    add_test(NAME dag.templates_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --templates)
    add_test(NAME dag.throws_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --throws)
    add_test(NAME dag.strings_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --strings)
    add_test(NAME dag.branches_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --branches)
    add_test(NAME dag.constraints_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --constraints)
    add_test(NAME dag.compounds_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --compounds)
    add_test(NAME dag.arrays_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --arrays)
    add_test(NAME dag.objects_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --objects)
    add_test(NAME dag.aliases_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --aliases)
    add_test(NAME dag.parameters_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --parameters)
    add_test(NAME dag.imports_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs")
    if(ANATOMIA_TSX)
      add_test(NAME dag.attributes_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/imports.mjs" --attributes)
      add_test(NAME dag.tsx_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/methods.mjs" --tsx)
    endif()
    add_test(NAME dag.heritage_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/methods.mjs" --heritage)
    add_test(NAME dag.nested_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/methods.mjs" --nested)
    add_test(NAME dag.methods_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/methods.mjs")
    add_test(NAME dag.typescript_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/typescript.mjs")
  endif()
  if(TARGET anatomia_repo)
    add_test(NAME dag.git_oracle COMMAND /usr/bin/env -i /bin/bash "${git_fixture}" oracle "${NODE_EXECUTABLE}" verify)
    add_test(NAME dag.repo_oracle COMMAND "${NODE_EXECUTABLE}" "${tests}/repo.mjs")
  endif()
  add_test(NAME dag.parity COMMAND "${NODE_EXECUTABLE}" --test "${tests}/parity.mjs")
  set_tests_properties(dag.parity PROPERTIES ENVIRONMENT "ANCHOR_PROBE=$<TARGET_FILE:anchor_probe>"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/..")
endif()
