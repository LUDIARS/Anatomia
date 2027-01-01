anatomia_add_library(routes app.cpp adjust.cpp analysis.cpp branch.cpp cache.cpp card_model.cpp
  card_model.hpp cost.cpp data.cpp data.hpp domain_map.cpp domain_organization.cpp domain_view.cpp
  flow.cpp harness.cpp integral.cpp knowledge.cpp knowledge.hpp knowledge_pages.cpp
  knowledge_pages.hpp patterns.cpp plan.cpp projects.cpp refactoring_task_sink.cpp
  refactoring_task_sink.hpp refactoring_tasks.cpp screens.cpp source_view.cpp spec_links.cpp
  test_suggestions.cpp web_cache.cpp)
target_link_libraries(anatomia_routes PUBLIC anatomia_project Lapilli::net
  PRIVATE anatomia_augur anatomia_branch anatomia_cache anatomia_contracts anatomia_cost
    anatomia_domains_authoring anatomia_domains_core anatomia_domains_retune anatomia_dynamic
    anatomia_entrypoints anatomia_harness anatomia_integral anatomia_js anatomia_knowledge
    anatomia_map anatomia_modules anatomia_obs anatomia_patterns anatomia_plan anatomia_providers
    anatomia_records anatomia_review anatomia_scenes anatomia_screens anatomia_spec anatomia_supply
    anatomia_web_access anatomia_web_cache anatomia_web_export anatomia_web_flow anatomia_web_source_view
    anatomia_web_test_suggestions)
ludiars_cxx_enable_strict_warnings(anatomia_routes)
target_sources(anatomia_routes PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES app.hpp)
