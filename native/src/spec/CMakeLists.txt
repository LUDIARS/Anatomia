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

target_sources(anatomia_spec_headers INTERFACE FILE_SET HEADERS FILES provider.hpp)
anatomia_add_library(spec
  cache.cpp embed_cache.cpp explicit.cpp harden.cpp input.hpp parse.cpp persist.cpp
  provider.cpp ratify.cpp semantic.cpp stability.cpp structural.cpp)
target_link_libraries(anatomia_spec PRIVATE anatomia_cache anatomia_js anatomia_knowledge_base
  Lapilli::crypto)
