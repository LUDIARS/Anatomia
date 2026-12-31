add_library(anatomia_trace_input OBJECT protocol.cpp wire_text.cpp wire_text.hpp event_fields.hpp)
anatomia_configure_target(anatomia_trace_input)
target_link_libraries(anatomia_trace_input PRIVATE anatomia_types)
ludiars_cxx_enable_strict_warnings(anatomia_trace_input)
if(LUDIARS_CXX_SANITIZE STREQUAL "asan-ubsan")
  ludiars_cxx_enable_sanitizers(anatomia_trace_input IMPLICIT_CONVERSION UNSIGNED_INTEGER_OVERFLOW)
endif()

# Embed the canonical files byte-for-byte at configure time. This also works outside the checkout.
function(anatomia_runtime_bytes output source)
  set(path "${PROJECT_SOURCE_DIR}/../runtime/${source}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
  file(READ "${path}" bytes HEX)
  string(REGEX REPLACE "(..)" "\\\\x\\1" literal "${bytes}")
  set(${output} "${literal}" PARENT_SCOPE)
endfunction()
anatomia_runtime_bytes(cpp_runtime cpp/anatomia_trace.hpp)
anatomia_runtime_bytes(cs_runtime csharp/AnatomiaTrace.cs)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/dynamic/runtime_bytes.hpp" CONTENT [=[
#pragma once
namespace anatomia::dynamic::detail {
inline constexpr char kCppRuntime[] = "@cpp_runtime@";
inline constexpr char kCsRuntime[] = "@cs_runtime@";
}
]=] @ONLY)

anatomia_add_library(dynamic $<TARGET_OBJECTS:anatomia_trace_input>
  inject_cpp.cpp inject_csharp.cpp json.cpp main_loop.cpp phase/signature.cpp
  record/ingest.cpp ringbuffer.cpp stitch.cpp viz/active.cpp viz/timeline.cpp
  viz/trace_source.cpp viz/where.cpp viz/window.hpp)
target_include_directories(anatomia_dynamic PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(anatomia_dynamic PUBLIC anatomia_integral PRIVATE Lapilli::crypto)
target_sources(anatomia_dynamic PUBLIC FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    inject_cpp.hpp
    inject_csharp.hpp
    json.hpp
    phase/signature.hpp
    record/ingest.hpp
    protocol.hpp
    ringbuffer.hpp
    stitch.hpp
    types.hpp
    viz/active.hpp
    viz/timeline.hpp
    viz/trace_source.hpp
    viz/where.hpp)
