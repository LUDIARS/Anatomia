anatomia_add_test(headers DOMAIN domains_program LINK anatomia_domains_program_headers)
anatomia_add_test(program DOMAIN domains_program)
anatomia_add_test(diagnose DOMAIN domains_program)
set_tests_properties(domains_program.program domains_program.diagnose PROPERTIES
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/08")
