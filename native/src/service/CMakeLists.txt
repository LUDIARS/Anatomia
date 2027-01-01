anatomia_add_library(service analysis_step.cpp arguments.cpp code_graph.cpp domain_map.cpp
  entrance.cpp jobs.cpp link.cpp scene_graph.cpp scene_source.cpp services.cpp settings.cpp
  symbol_search.cpp symbol_text.cpp)
target_link_libraries(anatomia_service PUBLIC anatomia_project Celeritas::celeritas portus::portus
  PRIVATE anatomia_fs anatomia_graph anatomia_js anatomia_knowledge anatomia_knowledge_base anatomia_screens)
ludiars_cxx_enable_strict_warnings(anatomia_service)
target_sources(anatomia_service PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES analysis_step.hpp arguments.hpp budget.hpp code_graph.hpp contract.hpp domain_map.hpp
    entrance.hpp jobs.hpp link.hpp scene_graph.hpp scene_source.hpp services.hpp settings.hpp
    symbol_search.hpp symbol_text.hpp)
