if(NOT TARGET ICU::i18n OR NOT TARGET ICU::uc)
  find_package(ICU REQUIRED COMPONENTS i18n uc)
endif()

anatomia_add_library(graph
  build.cpp cache.cpp detail.hpp edge_info.cpp in_memory.cpp order.cpp order.hpp
  override_dispatch.cpp reference_evidence.cpp reference_syntax.cpp symbol_lookup.cpp
  traverse.cpp type_resolve.cpp view_projection.cpp)
target_link_libraries(anatomia_graph PUBLIC anatomia_dag PRIVATE ICU::i18n ICU::uc)
target_sources(anatomia_graph PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES build.hpp cache.hpp in_memory.hpp override_dispatch.hpp query.hpp
        reference_evidence.hpp reference_syntax.hpp symbol_lookup.hpp traverse.hpp
        type_resolve.hpp view_projection.hpp)

# Use the common identity functions as soon as the cache and filesystem layers land.
if(TARGET anatomia_cache AND TARGET anatomia_fs)
  target_compile_definitions(anatomia_graph PRIVATE ANATOMIA_GRAPH_COMMON_CACHE=1)
  target_link_libraries(anatomia_graph PRIVATE anatomia_cache anatomia_fs Lapilli::crypto)
endif()
