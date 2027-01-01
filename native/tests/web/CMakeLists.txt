anatomia_add_test(auth DOMAIN web)
anatomia_add_test(idle DOMAIN web)
anatomia_add_test(request_usage DOMAIN web LINK Lapilli::crypto)
anatomia_add_test(routes DOMAIN web LINK Lapilli::crypto)
anatomia_add_test(server DOMAIN web)
target_include_directories(anatomia_test_web_routes PRIVATE "${PROJECT_SOURCE_DIR}/tests")
anatomia_add_test(flow DOMAIN web LINK anatomia_routes anatomia_project anatomia_cache
  anatomia_web_flow anatomia_fs)
anatomia_add_test(source_view DOMAIN web LINK anatomia_routes anatomia_core anatomia_contracts
  anatomia_web_source_view anatomia_fs)
anatomia_add_test(test_suggestions DOMAIN web LINK anatomia_routes anatomia_project anatomia_core
  anatomia_web_test_suggestions anatomia_fs)
foreach(name IN ITEMS flow source_view test_suggestions)
  target_include_directories(anatomia_test_web_${name} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
endforeach()
set_tests_properties(web.auth web.routes web.request_usage web.source_view web.flow
  web.test_suggestions PROPERTIES
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/10")
set_tests_properties(web.server PROPERTIES WORKING_DIRECTORY "$<TARGET_FILE_DIR:anatomia>"
  TIMEOUT 45 LABELS "web;concurrency")
add_dependencies(anatomia_test_web_server anatomia)
anatomia_add_test(waiting DOMAIN web LINK anatomia_routes anatomia_project anatomia_core anatomia_augur)
set_tests_properties(web.waiting PROPERTIES TIMEOUT 45 LABELS "web;concurrency")
anatomia_add_test(data_routes DOMAIN web LINK anatomia_routes anatomia_cost anatomia_dynamic)
