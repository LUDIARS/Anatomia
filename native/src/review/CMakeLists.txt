add_library(anatomia_review_headers INTERFACE)
target_link_libraries(anatomia_review_headers INTERFACE
  ludiars_cxx_usage anatomia_types anatomia_branch_headers anatomia_supply_headers)
target_sources(anatomia_review_headers INTERFACE
  FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    baseline.hpp
    boundary.hpp
    build.hpp
    business_domains.hpp
    complexity_snapshot.hpp
    declared_entrypoints.hpp
    domain_review.hpp
    domain_review_by_layer.hpp
    domain_review_format.hpp
    dual_layer_gate.hpp
    error.hpp
    format.hpp
    index.hpp
    json.hpp
    location.hpp
    pr_diff.hpp
    pr_diff_json.hpp
    quality_scores.hpp
    refactoring_opportunities.hpp
    refactoring_proposals.hpp
)

anatomia_add_library(review
  baseline.cpp boundary.cpp build.cpp business_domains.cpp complexity_snapshot.cpp
  complexity_summary.cpp declared_entrypoints.cpp
  domain_review.cpp domain_review_by_layer.cpp domain_review_format.cpp dual_layer_gate.cpp
  error.cpp format.cpp json.cpp locator.cpp locator.hpp pr_diff.cpp pr_diff_json.cpp
  quality_scores.cpp refactoring_opportunities.cpp refactoring_proposals.cpp)
target_link_libraries(anatomia_review PUBLIC anatomia_review_headers anatomia_core anatomia_supply
  PRIVATE anatomia_branch anatomia_domains_authoring anatomia_domains_core anatomia_domains_program
    anatomia_entrypoints anatomia_frameworks anatomia_harness anatomia_js anatomia_knowledge
    anatomia_knowledge_base anatomia_records Lapilli::crypto)
ludiars_cxx_enable_strict_warnings(anatomia_review)
