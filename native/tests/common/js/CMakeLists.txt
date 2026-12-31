foreach(component IN ITEMS gzip json_diagnostic node_path object regex text)
  anatomia_add_test(js_${component} DOMAIN common SOURCE test_${component}.cpp LINK anatomia_js)
  set_tests_properties(common.js_${component} PROPERTIES
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden")
endforeach()
