add_library(anatomia_knowledge_base_headers INTERFACE)
target_link_libraries(anatomia_knowledge_base_headers INTERFACE
  ludiars_cxx_usage anatomia_types)
target_sources(anatomia_knowledge_base_headers INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    identity.hpp
    markdown_line.hpp
    okf_types.hpp
    write_root.hpp
)

target_sources(anatomia_knowledge_base_headers INTERFACE FILE_SET HEADERS FILES okf_parser.hpp)
anatomia_add_library(knowledge_base identity.cpp markdown_line.cpp okf_parser.cpp write_root.cpp)
target_link_libraries(anatomia_knowledge_base PRIVATE anatomia_js Lapilli::crypto)
ludiars_cxx_enable_strict_warnings(anatomia_knowledge_base)
if(LUDIARS_CXX_SANITIZE STREQUAL "asan-ubsan")
  ludiars_cxx_enable_sanitizers(anatomia_knowledge_base IMPLICIT_CONVERSION UNSIGNED_INTEGER_OVERFLOW)
endif()
