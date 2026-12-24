add_library(anatomia_spec_headers INTERFACE)
target_link_libraries(anatomia_spec_headers INTERFACE
  ludiars_cxx_usage anatomia_types)
target_sources(anatomia_spec_headers INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    cache.hpp
    embed_cache.hpp
    error.hpp
    explicit.hpp
    harden.hpp
    parse.hpp
    persist.hpp
    ratify.hpp
    semantic.hpp
    stability.hpp
    structural.hpp
)
