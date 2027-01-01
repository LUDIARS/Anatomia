# Who may use the server, and from where. The routes and the server both ask.
anatomia_add_library(web_access auth.cpp source_view_request.cpp)
target_link_libraries(anatomia_web_access PUBLIC Lapilli::net PRIVATE Lapilli::crypto)
ludiars_cxx_enable_strict_warnings(anatomia_web_access)
target_sources(anatomia_web_access PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES auth.hpp source_view_request.hpp)

anatomia_add_library(web_source_view source_view_candidates.cpp source_view_content.cpp
  source_view_launch.cpp source_view_target.cpp)
target_link_libraries(anatomia_web_source_view PRIVATE anatomia_core anatomia_js Lapilli::crypto)
ludiars_cxx_enable_strict_warnings(anatomia_web_source_view)
target_sources(anatomia_web_source_view PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES source_view_candidates.hpp source_view_content.hpp source_view_launch.hpp source_view_target.hpp)

# The learning flow behind its routes: body checks, draft proposals and Discord attachments.
anatomia_add_library(web_flow discord_attachment.cpp flow_draft.cpp flow_input.cpp)
target_link_libraries(anatomia_web_flow PUBLIC Lapilli::net anatomia_domains_authoring
    anatomia_domains_discovery anatomia_domains_workflow
  PRIVATE anatomia_cache anatomia_core anatomia_domains_core anatomia_js anatomia_spec Lapilli::crypto)
ludiars_cxx_enable_strict_warnings(anatomia_web_flow)
target_sources(anatomia_web_flow PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES discord_attachment.hpp flow_draft.hpp flow_input.hpp)

# What a test suggestion request asks for, before Augur sees it.
anatomia_add_library(web_test_suggestions focused_testing_input.cpp ux_critical_policies.cpp)
target_link_libraries(anatomia_web_test_suggestions PUBLIC anatomia_augur anatomia_domains_focused_testing
  PRIVATE anatomia_frameworks)
ludiars_cxx_enable_strict_warnings(anatomia_web_test_suggestions)
target_sources(anatomia_web_test_suggestions PUBLIC FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src" FILES focused_testing_input.hpp test_suggestions.hpp ux_critical_policies.hpp)

anatomia_add_library(web idle.cpp request_usage.cpp routes.cpp server.cpp workers.cpp workers.hpp)
target_link_libraries(anatomia_web PUBLIC Lapilli::net anatomia_web_access
  PRIVATE Lapilli::crypto anatomia_obs anatomia_routes)
ludiars_cxx_enable_strict_warnings(anatomia_web)
target_sources(anatomia_web PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES idle.hpp request_usage.hpp routes.hpp server.hpp)

# Ship only the assets explicitly served by server.ts, independent of cwd and the source checkout.
set(panel_dir "${PROJECT_SOURCE_DIR}/../src/adapters/web/public")
set(panel_code "")
foreach(asset IN ITEMS index.html domain-view-logic.js web-views-logic.js deeplink-logic.js
                       source-view-logic.js source-view-panel.js)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${panel_dir}/${asset}")
  file(READ "${panel_dir}/${asset}" content)
  string(FIND "${content}" ")ANATOMIA_WEB\"" delimiter)
  if(NOT delimiter EQUAL -1)
    message(FATAL_ERROR "Raw string delimiter collision in ${asset}")
  endif()
  set(route "/${asset}")
  if(asset STREQUAL "index.html")
    set(route "/")
  endif()
  string(APPEND panel_code "if (path == \"${route}\") return R\"ANATOMIA_WEB(${content})ANATOMIA_WEB\";\n")
endforeach()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/panel_assets.inc" "${panel_code}")
target_include_directories(anatomia_web PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
