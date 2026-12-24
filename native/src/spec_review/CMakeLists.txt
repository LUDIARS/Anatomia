add_library(anatomia_spec_review_headers INTERFACE)
target_link_libraries(anatomia_spec_review_headers INTERFACE
  ludiars_cxx_usage anatomia_types)
target_sources(anatomia_spec_review_headers INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    format.hpp
    review.hpp
)
