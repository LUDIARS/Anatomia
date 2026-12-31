anatomia_add_test(taxonomy DOMAIN domains_retune)
anatomia_add_test(steps DOMAIN domains_retune)
anatomia_add_test(artifacts DOMAIN domains_retune LINK anatomia_core anatomia_domains_focused_testing)
anatomia_add_test(pipeline DOMAIN domains_retune LINK anatomia_core)
target_include_directories(anatomia_test_domains_retune_pipeline PRIVATE "${PROJECT_SOURCE_DIR}/tests")
target_include_directories(anatomia_test_domains_retune_artifacts PRIVATE "${PROJECT_SOURCE_DIR}/tests")
set_tests_properties(domains_retune.artifacts domains_retune.pipeline PROPERTIES ENVIRONMENT "ANATOMIA_PLUGIN_DIR=;ANATOMIA_VESTIGIUM=0")
foreach(input IN ITEMS taxonomy.json retune.json artifacts.json pass.json)
  configure_file("${PROJECT_SOURCE_DIR}/tests/golden/04/${input}" "${input}" COPYONLY)
endforeach()
set_tests_properties(domains_retune.steps PROPERTIES ENVIRONMENT
  "RETUNE_MAX_MODULES_PER_DOMAIN=7.5;RETUNE_MIN_NODES_PER_MODULE=0x4;RETUNE_HALT_AFTER=2")
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" domains_retune.taxonomy domains_retune.steps domains_retune.artifacts
  domains_retune.pipeline)
