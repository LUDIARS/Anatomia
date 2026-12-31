anatomia_add_test(settings DOMAIN service)
anatomia_add_test(link DOMAIN service LINK OpenSSL::Crypto)
set_tests_properties(service.link PROPERTIES TIMEOUT 120 LABELS "service;concurrency"
  WORKING_DIRECTORY "$<TARGET_FILE_DIR:anatomia>")
add_dependencies(anatomia_test_service_link anatomia)
foreach(name jobs operations scene_graph scene_source)
  anatomia_add_test(${name} DOMAIN service
    LINK OpenSSL::Crypto anatomia_project anatomia_knowledge)
  target_include_directories(anatomia_test_service_${name} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
  set_tests_properties(service.${name} PROPERTIES TIMEOUT 240 LABELS "service;concurrency")
endforeach()
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" service.settings service.link service.jobs
  service.operations service.scene_graph service.scene_source)
