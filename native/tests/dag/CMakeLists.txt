anatomia_add_test(parser DOMAIN dag)
set_tests_properties(dag.parser PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests")
anatomia_add_test(public_contract DOMAIN dag)

anatomia_add_fuzz_corpus(dag parser)
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" dag.parser dag.public_contract fuzz_corpus_parser)
