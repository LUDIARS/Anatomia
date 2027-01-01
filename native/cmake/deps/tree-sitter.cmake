# Match web-tree-sitter 0.25.10 and the four grammars shipped in tree-sitter-wasms 0.1.13.
# Only the pinned C sources participate. Do not configure upstream projects or run generators.
include_guard(GLOBAL)
include(FetchContent)
FetchContent_Declare(ts_runtime
  URL https://codeload.github.com/tree-sitter/tree-sitter/tar.gz/da6fe9beb4f7f67beb75914ca8e0d48ae48d6406
  URL_HASH SHA256=d7ccf512347cac69a151ff174140ae6563ea01c6424b62dd963c977cfa8a0992
  DOWNLOAD_EXTRACT_TIMESTAMP FALSE SOURCE_SUBDIR lib/include)
FetchContent_Declare(ts_cpp
  URL https://registry.npmjs.org/tree-sitter-cpp/-/tree-sitter-cpp-0.20.5.tgz
  URL_HASH SHA256=9caa0a196fe14c195268321f4e527c6b1a223a86a7341e015f13b9e8dd4c5950
  DOWNLOAD_EXTRACT_TIMESTAMP FALSE SOURCE_SUBDIR src/tree_sitter)
FetchContent_Declare(ts_c_sharp
  URL https://registry.npmjs.org/tree-sitter-c-sharp/-/tree-sitter-c-sharp-0.20.0.tgz
  URL_HASH SHA256=ba5607d20cd98724ab7caad42e03a1676d38b4cc76b66d9ee636c34a8b8a85d0
  DOWNLOAD_EXTRACT_TIMESTAMP FALSE SOURCE_SUBDIR src/tree_sitter)
FetchContent_Declare(ts_typescript
  URL https://registry.npmjs.org/tree-sitter-typescript/-/tree-sitter-typescript-0.20.5.tgz
  URL_HASH SHA256=672b2398dd8ea98b8b9afb9e56bd85a180300e470a67ff9dfbb73beb8a3b5a21
  DOWNLOAD_EXTRACT_TIMESTAMP FALSE SOURCE_SUBDIR common)
FetchContent_MakeAvailable(ts_runtime ts_cpp ts_c_sharp ts_typescript)

# Check the files even when an offline build supplies FETCHCONTENT_SOURCE_DIR_*.
function(anatomia_verify_tree_sitter)
  set(runtime "${ts_runtime_SOURCE_DIR}")
  set(cpp "${ts_cpp_SOURCE_DIR}")
  set(c_sharp "${ts_c_sharp_SOURCE_DIR}")
  set(ts "${ts_typescript_SOURCE_DIR}")
  foreach(group IN ITEMS parser c_sharp typescript tsx)
    set(manifest "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../grammar-pins/${group}.sha256")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${manifest}")
    file(STRINGS "${manifest}" pins)
    if(NOT pins)
      message(FATAL_ERROR "Missing Tree-sitter pins in ${manifest}")
    endif()
    foreach(pin IN LISTS pins)
      if(NOT pin MATCHES "^([0-9a-f]+)  (runtime|cpp|c_sharp|ts)/(.+)$")
        message(FATAL_ERROR "Malformed Tree-sitter pin in ${manifest}")
      endif()
      set(expected "${CMAKE_MATCH_1}")
      set(path "${${CMAKE_MATCH_2}}/${CMAKE_MATCH_3}")
      set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
      file(SHA256 "${path}" actual)
      if(NOT actual STREQUAL expected)
        message(FATAL_ERROR "Unexpected Tree-sitter input: ${path}")
      endif()
    endforeach()
  endforeach()
endfunction()
anatomia_verify_tree_sitter()

# Each generated parser must see its own tree_sitter/parser.h (C# uses ABI 13).
add_library(tree_sitter_runtime OBJECT "${ts_runtime_SOURCE_DIR}/lib/src/lib.c")
target_include_directories(tree_sitter_runtime PRIVATE "${ts_runtime_SOURCE_DIR}/lib/src")
target_include_directories(tree_sitter_runtime SYSTEM PUBLIC "${ts_runtime_SOURCE_DIR}/lib/include")
function(anatomia_tree_sitter_grammar name package)
  # The generated scanner and parser form one C package. Its private header never reaches DAG.
  set(directory "${package}/src")
  add_library(tree_sitter_${name} OBJECT "${directory}/parser.c" "${directory}/scanner.c")
  # The scanners define create() while the ABI declares create(void). In C23 these
  # are the same prototype, including for UBSan's indirect function type check.
  if(CMAKE_C_COMPILER_ID STREQUAL "Clang" AND CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    # CMake does not map C23 for clang-cl. Keep the same dialect with extensions
    # by passing the option through the driver's Clang argument interface.
    set_property(TARGET tree_sitter_${name} PROPERTY C_STANDARD)
    target_compile_options(tree_sitter_${name} PRIVATE /clang:-std=gnu23)
  else()
    set_target_properties(tree_sitter_${name} PROPERTIES C_STANDARD 23 C_STANDARD_REQUIRED YES)
  endif()
  target_include_directories(tree_sitter_${name} PRIVATE "${directory}")
  if(name STREQUAL "cpp")
    # Only the scanner defines the renamed symbol. parser.c still calls our reset adapter.
    set_source_files_properties("${directory}/scanner.c" PROPERTIES
      COMPILE_DEFINITIONS "tree_sitter_cpp_external_scanner_deserialize=anatomia_cpp_deserialize")
  endif()
endfunction()
anatomia_tree_sitter_grammar(cpp "${ts_cpp_SOURCE_DIR}")
anatomia_tree_sitter_grammar(c_sharp "${ts_c_sharp_SOURCE_DIR}")
anatomia_tree_sitter_grammar(typescript "${ts_typescript_SOURCE_DIR}/typescript")
anatomia_tree_sitter_grammar(tsx "${ts_typescript_SOURCE_DIR}/tsx")
foreach(component IN ITEMS runtime cpp c_sharp typescript tsx)
  lorica_harden_target(tree_sitter_${component})
  if(LUDIARS_CXX_SANITIZE STREQUAL "asan-ubsan")
    ludiars_cxx_enable_sanitizers(tree_sitter_${component})
  endif()
endforeach()
