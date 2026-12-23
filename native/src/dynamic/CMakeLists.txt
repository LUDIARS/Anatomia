add_library(anatomia_dynamic INTERFACE)
target_link_libraries(anatomia_dynamic INTERFACE ludiars_cxx_usage anatomia_types anatomia_integral)
target_sources(anatomia_dynamic INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    inject_cpp.hpp
    inject_csharp.hpp
    phase/signature.hpp
    protocol.hpp
    record/ingest.hpp
    ringbuffer.hpp
    stitch.hpp
    viz/active.hpp
    viz/timeline.hpp
    viz/trace_source.hpp
    viz/where.hpp)
