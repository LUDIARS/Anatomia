cmake_minimum_required(VERSION 3.25)

# Ubuntu installs versioned clang binaries. Honor CC/CXX, -D and toolchain files.
if(NOT CMAKE_TOOLCHAIN_FILE AND NOT DEFINED ENV{CMAKE_TOOLCHAIN_FILE})
  if(CMAKE_HOST_WIN32)
    set(cc_names clang-cl)
    set(cxx_names clang-cl)
    find_program(CMAKE_LINKER NAMES lld-link REQUIRED)
  else()
    set(cc_names clang-18 clang)
    set(cxx_names clang++-18 clang++)
  endif()
  if(NOT DEFINED ENV{CC})
    find_program(CMAKE_C_COMPILER NAMES ${cc_names} REQUIRED)
  endif()
  if(NOT DEFINED ENV{CXX})
    find_program(CMAKE_CXX_COMPILER NAMES ${cxx_names} REQUIRED)
  endif()
endif()

project(anatomia_native VERSION 0.1.0 LANGUAGES C CXX)
foreach(lang IN ITEMS C CXX)
  if(NOT CMAKE_${lang}_COMPILER_ID STREQUAL "Clang" OR
     CMAKE_${lang}_COMPILER_VERSION VERSION_LESS 18)
    message(FATAL_ERROR "Anatomia requires clang 18 or newer for ${lang}")
  endif()
  if(WIN32 AND NOT CMAKE_${lang}_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    message(FATAL_ERROR "Use clang-cl on Windows")
  endif()
endforeach()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(anatomia_required_standard 23)
set(LUDIARS_CXX_STANDARD "${anatomia_required_standard}" CACHE STRING "C++ standard for the baseline")
if(NOT LUDIARS_CXX_STANDARD STREQUAL anatomia_required_standard)
  message(FATAL_ERROR "Anatomia requires LUDIARS_CXX_STANDARD=23")
endif()
# Lorica owns the standard library hardening profile (AIFormat C2.9).
if(LUDIARS_CXX_HARDENING)
  message(FATAL_ERROR "Use Lorica alone, without LUDIARS_CXX_HARDENING")
endif()
if(WIN32)
  set(LUDIARS_CXX_MSVC_CONFORMANCE ON)
endif()
include(cmake/LudiarsCxxBaseline.cmake)
include(cmake/AnatomiaTargets.cmake)
include(cmake/dependencies.cmake)
if(LUDIARS_CXX_SANITIZE STREQUAL "asan-ubsan" AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  # Only the layers that opt in to the conversion checks are affected.
  add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fsanitize-ignorelist=${CMAKE_CURRENT_SOURCE_DIR}/cmake/sanitize-ignore.txt>")
endif()
include(CTest)

add_library(anatomia_types INTERFACE)
target_link_libraries(anatomia_types INTERFACE ludiars_cxx_usage Lapilli::core)
target_sources(anatomia_types INTERFACE FILE_SET HEADERS BASE_DIRS src
  FILES src/common/types.hpp src/common/expected.hpp)

# Check the public contracts individually until their implementation targets own them.
target_sources(anatomia_types INTERFACE FILE_SET HEADERS BASE_DIRS src
  FILES
    src/domains/core/detect.hpp
    src/domains/core/engine.hpp
    src/domains/core/error.hpp
    src/domains/core/matcher.hpp
    src/domains/core/ontology.hpp
    src/domains/core/predicate.hpp
    src/domains/core/presets.hpp
    src/domains/core/template.hpp
    src/domains/discovery/investigate_orphans.hpp
    src/domains/focused_testing/focused_testing.hpp
    src/domains/retune/error.hpp
    src/domains/retune/gather.hpp
    src/domains/retune/graph_stats.hpp
    src/domains/retune/grouping.hpp
    src/domains/retune/llm.hpp
    src/domains/retune/load_taxonomy.hpp
    src/domains/retune/pipeline.hpp
    src/domains/retune/prompts.hpp
    src/domains/retune/register.hpp
    src/domains/retune/screens.hpp
    src/domains/retune/state.hpp
    src/domains/retune/steps.hpp
    src/domains/retune/taxonomy_ops.hpp
    src/domains/retune/taxonomy_store.hpp
    src/domains/retune/types.hpp
    src/domains/retune/validation.hpp)

# Keep the original DAG and tests available before their owners add layer files.
if(NOT EXISTS "${PROJECT_SOURCE_DIR}/src/dag/CMakeLists.txt")
  anatomia_add_library(dag src/dag/hash.cpp src/dag/merkle.cpp)
endif()
anatomia_add_layers("${PROJECT_SOURCE_DIR}/src")
target_link_libraries(anatomia_dag PRIVATE Lapilli::crypto)

# Command and tool implementations can call any registered layer without editing the tables.
get_property(layers GLOBAL PROPERTY ANATOMIA_LAYERS)
include(cmake/Entrypoints.cmake)
foreach(entry IN ITEMS cli mcp)
  if(entry STREQUAL "cli")
    set(exe anatomia)
  else()
    set(exe anatomia-mcp)
  endif()
  add_executable(${exe} src/${entry}/main.cpp)
  anatomia_configure_target(${exe})
  ludiars_cxx_enable_strict_warnings(${exe})
  # Praesidium accepts numeric defines but not quoted strings.
  target_compile_definitions(${exe} PRIVATE
    ANATOMIA_APP_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    ANATOMIA_APP_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    ANATOMIA_APP_VERSION_PATCH=${PROJECT_VERSION_PATCH})
  target_link_libraries(anatomia_${entry} PRIVATE ${layers})
  target_link_libraries(${exe} PRIVATE anatomia_${entry})
  anatomia_place_runtime(${exe})
endforeach()

if(BUILD_TESTING)
  include(cmake/AnatomiaTest.cmake)
  anatomia_add_test(expected DOMAIN common OWN_MAIN SOURCE tests/common/test_expected.cpp)
  anatomia_add_test(js_headers DOMAIN common SOURCE tests/common/js/test_headers.cpp LINK anatomia_js)
  anatomia_add_test(json_records DOMAIN common OWN_MAIN SOURCE tests/common/test_json_records.cpp LINK anatomia_records)
  anatomia_add_test(hash DOMAIN dag OWN_MAIN SOURCE tests/dag/test_hash.cpp)
  anatomia_add_test(merkle DOMAIN dag OWN_MAIN SOURCE tests/dag/test_merkle.cpp
    ARGS "${PROJECT_SOURCE_DIR}/tests/ref-dag/merkle.golden")
  anatomia_add_layers("${PROJECT_SOURCE_DIR}/tests")
  anatomia_require_tests("${PROJECT_SOURCE_DIR}" common.expected common.json_records dag.hash dag.merkle common.js_headers)
  anatomia_require_tests(tests/cli cli.registry cli.types)
  anatomia_require_tests(tests/common/js common.js_gzip common.js_node_path
    common.js_object common.js_regex common.js_text)
  anatomia_require_tests(tests/mcp mcp.registry)
  anatomia_require_tests(tests/cli cli.cache_stats)
  anatomia_require_tests(tests/cache cache.store cache.transcript cache.redis_store cache.redis_text_store)
  anatomia_require_tests(tests/cost cost.aggregate cost.feed)
  anatomia_require_tests(tests/fs fs.git_ignore fs.repo_path fs.walk)
  anatomia_require_tests(tests/obs obs.request_usage obs.request_usage_report obs.vestigium obs.contracts)
  anatomia_require_tests(tests/branch branch.headers)
  anatomia_require_tests(tests/code_checks code_checks.headers code_checks.rules)
  anatomia_require_tests(tests/context context.load_context)
  anatomia_require_tests(tests/core core.analyze)
  anatomia_require_tests(tests/dag dag.parser dag.public_contract fuzz_corpus_parser
    dag.analysis dag.context dag.projection dag.reference)
  anatomia_require_tests(tests/domains/core domains.public_contract)
  anatomia_require_tests(tests/domains/core domains_core.headers)
  anatomia_require_tests(tests/domains/core domains_core.match domains_core.detection)
  anatomia_require_tests(tests/domains/retune domains_retune.taxonomy domains_retune.steps domains_retune.artifacts)
  anatomia_require_tests(tests/domains/focused_testing domains_focused_testing.facts)
  anatomia_require_tests(tests/domains/authoring domains_authoring.headers)
  anatomia_require_tests(tests/domains/program domains_program.headers)
  anatomia_require_tests(tests/domains/workflow domains_workflow.headers)
  anatomia_require_tests(tests/dynamic dynamic.headers)
  anatomia_require_tests(tests/entrypoints entrypoints.headers)
  anatomia_require_tests(tests/frameworks frameworks.headers)
  anatomia_require_tests(tests/graph graph.build graph.query graph.cache)
  anatomia_require_tests(tests/integral integral.headers)
  anatomia_require_tests(tests/knowledge knowledge.headers knowledge.canonical_json knowledge.log
    knowledge.interop knowledge.code_symbol knowledge.artifact_writer)
  anatomia_require_tests(tests/knowledge/base knowledge_base.headers)
  anatomia_require_tests(tests/knowledge/base knowledge_base.okf_parser fuzz_corpus_okf_parser)
  anatomia_require_tests(tests/modules modules.headers)
  anatomia_require_tests(tests/patterns patterns.headers)
  anatomia_require_tests(tests/project project.store)
  anatomia_require_tests(tests/providers providers.headers)
  anatomia_require_tests(tests/review review.headers)
  anatomia_require_tests(tests/scenes scenes.headers)
  anatomia_require_tests(tests/screens screens.headers)
  anatomia_require_tests(tests/spec spec.headers)
  anatomia_require_tests(tests/spec spec.evidence spec.link spec.context spec.stability spec.commands)
  anatomia_require_tests(tests/spec_review spec_review.headers spec_review.review)
  anatomia_require_tests(tests/supply supply.headers supply.metrics)
  anatomia_require_tests(tests/service service.settings service.link)
  anatomia_require_tests(tests/web web.auth web.idle web.request_usage web.routes web.server)
  anatomia_require_tests(tests/web/export web_export.headers)
endif()
ludiars_cxx_check_targets(PREFIX anatomia MODE FATAL_ERROR)
