anatomia_add_test(taxonomy DOMAIN domains_retune)
anatomia_add_test(steps DOMAIN domains_retune)
foreach(input IN ITEMS taxonomy.json retune.json)
  configure_file("${PROJECT_SOURCE_DIR}/tests/golden/04/${input}" "${input}" COPYONLY)
endforeach()
set_tests_properties(domains_retune.steps PROPERTIES ENVIRONMENT
  "RETUNE_MAX_MODULES_PER_DOMAIN=7.5;RETUNE_MIN_NODES_PER_MODULE=0x4;RETUNE_HALT_AFTER=2")
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" domains_retune.taxonomy domains_retune.steps)
