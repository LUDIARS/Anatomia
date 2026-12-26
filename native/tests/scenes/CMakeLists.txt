anatomia_add_test(headers DOMAIN scenes LINK anatomia_scenes_headers)
anatomia_add_test(store DOMAIN scenes LINK Lapilli::crypto)
set_tests_properties(scenes.store PROPERTIES
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/08")
anatomia_add_test(canonical DOMAIN scenes)
anatomia_add_test(reach DOMAIN scenes LINK Lapilli::crypto)
set_tests_properties(scenes.reach PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/08")
