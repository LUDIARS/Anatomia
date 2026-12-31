anatomia_add_test(domain_locator DOMAIN web_cache LINK Lapilli::crypto)
anatomia_add_test(graph DOMAIN web_cache LINK Lapilli::crypto)
anatomia_add_test(entries DOMAIN web_cache
  LINK Lapilli::crypto anatomia_mcp anatomia_web anatomia_routes)
anatomia_add_test(views DOMAIN web_cache
  LINK Lapilli::crypto anatomia_domains_retune anatomia_domains_view anatomia_integral anatomia_js
    anatomia_knowledge anatomia_modules anatomia_review anatomia_screens anatomia_web_export)
anatomia_add_test(jobs DOMAIN web_cache LINK Lapilli::crypto anatomia_project)
anatomia_add_test(routes DOMAIN web_cache LINK Lapilli::crypto anatomia_web anatomia_routes)
set_tests_properties(web_cache.domain_locator web_cache.graph web_cache.entries web_cache.views
  web_cache.jobs web_cache.routes PROPERTIES
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/03/web-cache"
  ENVIRONMENT "ANATOMIA_VESTIGIUM=0"
  ENVIRONMENT_MODIFICATION "ANATOMIA_CACHE_REDIS=unset:;ANATOMIA_RESULT_CACHE_REDIS=unset:;ANATOMIA_PLUGIN_DIR=unset:")
foreach(name IN ITEMS domain_locator graph entries views jobs routes)
  ludiars_cxx_enable_strict_warnings(anatomia_test_web_cache_${name})
endforeach()
