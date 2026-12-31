anatomia_add_library(domains_focus_policy focused_testing.cpp inputs.hpp)
target_link_libraries(anatomia_domains_focus_policy PRIVATE anatomia_js)

anatomia_add_library(domains_focused_testing context.cpp json.cpp)
target_link_libraries(anatomia_domains_focused_testing PRIVATE anatomia_domains_focus_policy)
target_sources(anatomia_domains_focused_testing PUBLIC FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src" FILES json.hpp)
