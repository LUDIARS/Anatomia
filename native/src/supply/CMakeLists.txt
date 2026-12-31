add_library(anatomia_supply_headers INTERFACE)
target_link_libraries(anatomia_supply_headers INTERFACE
  ludiars_cxx_usage anatomia_types anatomia_providers_headers)
target_sources(anatomia_supply_headers INTERFACE
  FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    ../core/bundle.hpp
    ../core/verdict.hpp
    bundle.hpp
    cache.hpp
    detectors.hpp
    error.hpp
    gates/convention_drift.hpp
    gates/coupling_delta.hpp
    gates/duplication.hpp
    gates/plan_conformance.hpp
    gates/rule_conformance.hpp
    gates/spec_linkage.hpp
    gates/types.hpp
    hotspots.hpp
    katakana_latin.hpp
    landing.hpp
    metrics.hpp
    plan/build.hpp
    plan/collect.hpp
    plan/conformance.hpp
    plan/data_defs.hpp
    plan/decompose_fallback.hpp
    plan/decompose_llm.hpp
    plan/duplicates.hpp
    plan/exemplar.hpp
    plan/format.hpp
    plan/format_okf.hpp
    plan/hints.hpp
    plan/index.hpp
    plan/layer_warnings.hpp
    plan/public_api.hpp
    plan/store.hpp
    plan/types.hpp
    plan/ux_critical_bridge.hpp
    relevance.hpp
    thresholds.hpp
    verify.hpp
    verify_inputs.hpp
)

anatomia_add_library(supply
  cache.cpp detectors.cpp error.cpp hotspots.cpp katakana_latin.cpp landing.cpp metrics.cpp
  relevance.cpp thresholds.cpp verify_inputs.cpp gates/types.cpp)
target_link_libraries(anatomia_supply PUBLIC anatomia_supply_headers anatomia_graph
  PRIVATE anatomia_cache anatomia_js)
add_subdirectory(plan)
