anatomia_add_test(parser DOMAIN dag)
set_tests_properties(dag.parser PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests")

# Corpus names are fixed by C3.8. Keep the runner independent of the libFuzzer runtime.
function(anatomia_add_fuzz_corpus module name)
  set(test_name "fuzz_corpus_${name}")
  set(target "anatomia_${test_name}")
  set(root "${PROJECT_SOURCE_DIR}/fuzz/${module}")
  add_executable(${target} "test_${name}_corpus.cpp" "${root}/fuzz_${name}.cpp")
  anatomia_configure_target(${target})
  target_link_libraries(${target} PRIVATE anatomia_${module} Lapilli::test_main)
  ludiars_cxx_enable_strict_warnings(${target})
  if(LUDIARS_CXX_SANITIZE STREQUAL "asan-ubsan")
    ludiars_cxx_enable_sanitizers(${target} IMPLICIT_CONVERSION UNSIGNED_INTEGER_OVERFLOW)
  endif()
  add_test(NAME "${test_name}" COMMAND ${target})
  set_tests_properties("${test_name}" PROPERTIES LABELS "sanitize"
    WORKING_DIRECTORY "${root}/corpus/${name}")
endfunction()

anatomia_add_fuzz_corpus(dag parser)
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" dag.parser fuzz_corpus_parser)
