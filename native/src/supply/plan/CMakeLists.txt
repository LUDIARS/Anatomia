# The planner sits above the supply layer: it also reads the domain map and the knowledge log.
anatomia_add_library(plan conformance.cpp json.cpp store.cpp ux_critical_bridge.cpp
  ../gates/plan_conformance.cpp detail.hpp)
target_link_libraries(anatomia_plan PUBLIC anatomia_supply_headers anatomia_map
  PRIVATE anatomia_js anatomia_knowledge anatomia_supply Lapilli::crypto)
target_sources(anatomia_plan PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES json.hpp)
ludiars_cxx_enable_strict_warnings(anatomia_plan)
