anatomia_add_test(aggregate DOMAIN cost)
anatomia_add_test(feed DOMAIN cost)
set_tests_properties(cost.aggregate PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_property(TEST cost.feed APPEND PROPERTY LABELS concurrency)
