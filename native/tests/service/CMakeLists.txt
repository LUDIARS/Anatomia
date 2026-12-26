anatomia_add_test(settings DOMAIN service)
anatomia_add_test(link DOMAIN service LINK OpenSSL::Crypto)
set_tests_properties(service.link PROPERTIES TIMEOUT 120 LABELS "service;concurrency"
  WORKING_DIRECTORY "$<TARGET_FILE_DIR:anatomia>")
add_dependencies(anatomia_test_service_link anatomia)
