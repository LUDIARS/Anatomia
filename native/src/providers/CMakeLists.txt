add_library(anatomia_providers_headers INTERFACE)
target_link_libraries(anatomia_providers_headers INTERFACE
  ludiars_cxx_usage anatomia_types)
target_sources(anatomia_providers_headers INTERFACE
  FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    anthropic_llm.hpp
    claude_cli_llm.hpp
    concordia_cost.hpp
    contracts/anthropic_model.contract.hpp
    contracts/runtime.hpp
    error.hpp
    hash_embedder.hpp
    index.hpp
    openai_embedder.hpp
    types.hpp
)

anatomia_add_library(providers
  anthropic_llm.cpp claude_cli_llm.cpp concordia_cost.cpp contracts/anthropic_model.contract.cpp
  contracts/runtime.cpp error.cpp hash_embedder.cpp http_post.cpp http_post.hpp index.cpp
  openai_embedder.cpp)
target_link_libraries(anatomia_providers PUBLIC anatomia_providers_headers
  PRIVATE anatomia_cache anatomia_contracts anatomia_js Lapilli::net Lapilli::one_shot)
