include_guard(GLOBAL)
include(FetchContent)

# Define Lorica here so its functions and targets are also available to sibling layers.
set(LORICA_BUILD_TESTS OFF)
# Celeritas checks its contracts at run time.
set(LORICA_BUILD_CONTRACTS ON)
set(LORICA_BUILD_PROTECTION OFF)
FetchContent_Declare(lorica
  GIT_REPOSITORY https://github.com/LUDIARS/Lorica.git
  GIT_TAG bf6e494bb709b9c567e1f73c40968e35553dffe1
  GIT_SUBMODULES "")
FetchContent_MakeAvailable(lorica)
lorica_use_iso_cxx23()

# Prefer the gitlink. Reject a stale checkout before evaluating its build files.
set(lapilli_pin ddb3a35b009984e492e29c0a25997b68fbae0d78)
set(lapilli_checkout "${CMAKE_CURRENT_LIST_DIR}/../../lib/lapilli")
if(NOT FETCHCONTENT_SOURCE_DIR_LAPILLI AND EXISTS "${lapilli_checkout}/.git")
  find_package(Git REQUIRED)
  execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${lapilli_checkout}" rev-parse HEAD
    COMMAND_ERROR_IS_FATAL ANY OUTPUT_VARIABLE lapilli_head OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(NOT lapilli_head STREQUAL lapilli_pin)
    message(FATAL_ERROR "Wrong lib/lapilli revision. Run git submodule update --init at the repository root.")
  endif()
  file(REAL_PATH "${lapilli_checkout}" FETCHCONTENT_SOURCE_DIR_LAPILLI)
endif()
# Lapilli pins nlohmann_json 3.11.3 and Boost 1.87.0 by SHA-256 in LapilliDependencies.cmake.
FetchContent_Declare(lapilli
  GIT_REPOSITORY https://github.com/LUDIARS/Lapilli.git
  GIT_TAG ${lapilli_pin}
  GIT_SUBMODULES ""
  SOURCE_SUBDIR native)
FetchContent_MakeAvailable(lapilli)
foreach(component IN ITEMS core crypto net one_shot test_main)
  if(NOT TARGET Lapilli::${component})
    message(FATAL_ERROR "Anatomia requires Lapilli::${component}")
  endif()
  # Lapilli applies lorica_harden_target itself. Instrument its objects, too.
  target_link_libraries(lapilli_${component} PUBLIC ludiars_cxx_usage PRIVATE ludiars_cxx_warnings)
endforeach()

# Load dependency descriptors in name order, never source files.
anatomia_entries(extensions "${CMAKE_CURRENT_LIST_DIR}/deps")
foreach(extension IN LISTS extensions)
  if(extension MATCHES "[.]cmake$" AND NOT IS_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/deps/${extension}")
    include("${CMAKE_CURRENT_LIST_DIR}/deps/${extension}")
  endif()
endforeach()
