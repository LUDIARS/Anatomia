anatomia_add_library(web_cache domain_locator.cpp graph_split.cpp log2.cpp store.cpp domain_locator_comments.cpp
  domain_locator_store.cpp files.cpp files.hpp)
target_link_libraries(anatomia_web_cache PUBLIC anatomia_core anatomia_web_export PRIVATE anatomia_js Lapilli::crypto)
ludiars_cxx_enable_strict_warnings(anatomia_web_cache)
target_sources(anatomia_web_cache PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES domain_locator.hpp domain_locator_comments.hpp domain_locator_store.hpp graph_split.hpp
    log2.hpp store.hpp types.hpp)
