add_library(anatomia_spec_review_headers INTERFACE)
target_link_libraries(anatomia_spec_review_headers INTERFACE
  ludiars_cxx_usage anatomia_types)
target_sources(anatomia_spec_review_headers INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    format.hpp
    review.hpp
)

anatomia_add_library(spec_review format.cpp report.hpp review.cpp)
target_link_libraries(anatomia_spec_review PRIVATE anatomia_js)
# An absolute path, unlike __FILE__, whatever prefix a compiler cache maps away.
get_filename_component(package_root "${PROJECT_SOURCE_DIR}/.." ABSOLUTE)
set_source_files_properties(review.cpp TARGET_DIRECTORY anatomia_spec_review PROPERTIES
  COMPILE_DEFINITIONS "ANATOMIA_PACKAGE_ROOT=\"${package_root}\"")
