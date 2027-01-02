# The planner sits above the supply layer: it also reads the domain map, the knowledge log and the
# program layers.
anatomia_add_library(plan build.cpp collect.cpp conformance.cpp data_defs.cpp
  decompose_fallback.cpp decompose_llm.cpp duplicates.cpp exemplar.cpp format.cpp format_okf.cpp
  hints.cpp json.cpp layer_warnings.cpp public_api.cpp store.cpp ux_critical_bridge.cpp
  ../gates/plan_conformance.cpp detail.hpp lines.hpp)
target_link_libraries(anatomia_plan PUBLIC anatomia_supply_headers anatomia_map
  PRIVATE anatomia_core anatomia_domains_authoring anatomia_domains_program anatomia_js
    anatomia_knowledge anatomia_providers anatomia_supply Lapilli::crypto Lapilli::one_shot)
target_sources(anatomia_plan PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES json.hpp)
ludiars_cxx_enable_strict_warnings(anatomia_plan)
