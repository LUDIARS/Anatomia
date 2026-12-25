anatomia_add_library(graph
  build.cpp cache.cpp detail.hpp edge_info.cpp in_memory.cpp order.cpp order.hpp
  override_dispatch.cpp reference_evidence.cpp reference_syntax.cpp symbol_lookup.cpp
  traverse.cpp type_resolve.cpp view_projection.cpp)
target_compile_definitions(anatomia_graph PRIVATE ANATOMIA_GRAPH_COMMON_CACHE=1)
target_link_libraries(anatomia_graph PUBLIC anatomia_dag
  PRIVATE anatomia_cache anatomia_fs anatomia_js Lapilli::crypto)
target_sources(anatomia_graph PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES build.hpp cache.hpp error.hpp in_memory.hpp override_dispatch.hpp query.hpp
        reference_evidence.hpp reference_syntax.hpp symbol_lookup.hpp traverse.hpp
        type_resolve.hpp view_projection.hpp)
