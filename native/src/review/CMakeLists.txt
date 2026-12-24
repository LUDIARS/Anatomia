add_library(anatomia_review_headers INTERFACE)
target_link_libraries(anatomia_review_headers INTERFACE
  ludiars_cxx_usage anatomia_types anatomia_branch_headers anatomia_supply_headers)
target_sources(anatomia_review_headers INTERFACE
  FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    baseline.hpp
    boundary.hpp
    build.hpp
    complexity_snapshot.hpp
    declared_entrypoints.hpp
    domain_review.hpp
    domain_review_by_layer.hpp
    domain_review_format.hpp
    dual_layer_gate.hpp
    error.hpp
    format.hpp
    index.hpp
    location.hpp
    pr_diff.hpp
    quality_scores.hpp
    refactoring_opportunities.hpp
    refactoring_proposals.hpp
)
