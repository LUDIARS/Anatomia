anatomia_add_library(routes app.cpp adjust.cpp analysis.cpp branch.cpp cache.cpp cost.cpp data.cpp
  domain_map.cpp domain_organization.cpp domain_view.cpp flow.cpp harness.cpp integral.cpp patterns.cpp
  plan.cpp projects.cpp refactoring_tasks.cpp screens.cpp source_view.cpp spec_links.cpp
  test_suggestions.cpp web_cache.cpp)
target_link_libraries(anatomia_routes PUBLIC anatomia_project Lapilli::net
  PRIVATE anatomia_augur anatomia_contracts anatomia_entrypoints anatomia_providers anatomia_screens
    anatomia_spec anatomia_supply_ux_critical anatomia_web_access anatomia_web_flow anatomia_web_source_view
    anatomia_web_test_suggestions)
ludiars_cxx_enable_strict_warnings(anatomia_routes)
target_sources(anatomia_routes PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES app.hpp)
