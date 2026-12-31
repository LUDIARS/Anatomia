anatomia_add_test(auth DOMAIN web)
anatomia_add_test(idle DOMAIN web)
anatomia_add_test(request_usage DOMAIN web LINK Lapilli::crypto)
anatomia_add_test(routes DOMAIN web LINK Lapilli::crypto)
anatomia_add_test(server DOMAIN web)
target_include_directories(anatomia_test_web_routes PRIVATE "${PROJECT_SOURCE_DIR}/tests")
anatomia_add_test(source_view DOMAIN web LINK anatomia_routes anatomia_core anatomia_contracts
  anatomia_web_source_view anatomia_fs)
target_include_directories(anatomia_test_web_source_view PRIVATE "${PROJECT_SOURCE_DIR}/tests")
set_tests_properties(web.auth web.routes web.request_usage web.source_view PROPERTIES
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/10")
set_tests_properties(web.server PROPERTIES WORKING_DIRECTORY "$<TARGET_FILE_DIR:anatomia>"
  TIMEOUT 45 LABELS "web;concurrency")
add_dependencies(anatomia_test_web_server anatomia)
