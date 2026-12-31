anatomia_add_library(web_cache build.cpp business_domain_view.cpp domain_correspondence.cpp domain_locator.cpp
  domain_locator_comments.cpp domain_locator_store.cpp entrypoint_view.cpp files.cpp files.hpp
  graph_split.cpp json.cpp log2.cpp module_access.cpp prepare.cpp program_domain_view.cpp
  refactoring_signals.cpp refactoring_signals.hpp scene_modules.cpp scene_view.cpp search.cpp
  search_corpus.cpp store.cpp)
target_link_libraries(anatomia_web_cache PUBLIC anatomia_core anatomia_modules anatomia_web_export
  PRIVATE anatomia_domains_core anatomia_domains_program anatomia_domains_retune
    anatomia_domains_view anatomia_entrypoints anatomia_frameworks anatomia_graph
    anatomia_integral anatomia_js anatomia_knowledge anatomia_knowledge_base anatomia_map
    anatomia_obs anatomia_patterns anatomia_project anatomia_records anatomia_review
    anatomia_scenes anatomia_screens anatomia_supply Lapilli::crypto)
ludiars_cxx_enable_strict_warnings(anatomia_web_cache)
target_sources(anatomia_web_cache PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES build.hpp business_domain_view.hpp domain_correspondence.hpp domain_locator.hpp
    domain_locator_comments.hpp domain_locator_store.hpp entrypoint_view.hpp graph_split.hpp
    json.hpp log2.hpp module_access.hpp prepare.hpp program_domain_view.hpp scene_modules.hpp scene_view.hpp
    search.hpp search_corpus.hpp store.hpp types.hpp)
