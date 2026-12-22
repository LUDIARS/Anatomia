function(anatomia_configure_target target)
  target_link_libraries(${target} PUBLIC ludiars_cxx_usage PRIVATE ludiars_cxx_warnings)
  target_include_directories(${target} PUBLIC "${PROJECT_SOURCE_DIR}/src")
  ludiars_cxx_mark_warnings_compliant(${target})
  ludiars_cxx_mark_logic_layer(${target})
  lorica_harden_target(${target})
endfunction()

# A layer can supply sources here or via target_sources in its own CMakeLists.txt.
function(anatomia_add_library layer)
  set(target "anatomia_${layer}")
  add_library(${target} STATIC ${ARGN})
  anatomia_configure_target(${target})
  target_link_libraries(${target} PUBLIC anatomia_types)
  set_property(GLOBAL APPEND PROPERTY ANATOMIA_LAYERS ${target})
endfunction()

function(anatomia_add_layers root)
  file(GLOB lists CONFIGURE_DEPENDS
    "${root}/*/CMakeLists.txt"
    "${root}/domains/*/CMakeLists.txt"
    "${root}/knowledge/*/CMakeLists.txt"
    "${root}/web/*/CMakeLists.txt")
  list(SORT lists)
  foreach(list_file IN LISTS lists)
    get_filename_component(directory "${list_file}" DIRECTORY)
    add_subdirectory("${directory}")
  endforeach()
endfunction()
