anatomia_add_test(redis_store DOMAIN cache)
anatomia_add_test(redis_text_store DOMAIN cache LINK lapilli_boost Lapilli::net)
set_property(TEST cache.redis_text_store APPEND PROPERTY LABELS concurrency)
anatomia_add_test(store DOMAIN cache LINK anatomia_plugins)
anatomia_add_test(transcript DOMAIN cache)
set_tests_properties(cache.store cache.transcript PROPERTIES
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/01"
  ENVIRONMENT "ANATOMIA_CACHE_DIR=;ANATOMIA_CACHE_REDIS=;ANATOMIA_CACHE_LOG=")
set_property(TEST cache.store cache.transcript APPEND PROPERTY LABELS concurrency)
