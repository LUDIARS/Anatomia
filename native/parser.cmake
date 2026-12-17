# Configure-time validation only. Never fetch, install or regenerate grammar code.
enable_language(C)
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/parser.sha256" pins)
if(ANATOMIA_TYPESCRIPT)
  file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/typescript.sha256" ts_pins)
  list(APPEND pins ${ts_pins})
endif()
if(ANATOMIA_TSX)
  file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/tsx.sha256" tsx_pins)
  list(APPEND pins ${tsx_pins})
endif()
foreach(pin IN LISTS pins)
  if(NOT pin MATCHES "^([0-9a-f]+)  (.+)$")
    message(FATAL_ERROR "Invalid Tree-sitter pin")
  endif()
  set(expected "${CMAKE_MATCH_1}")
  set(path "${ANATOMIA_TS_ROOT}/${CMAKE_MATCH_2}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
  file(SHA256 "${path}" actual)
  if(NOT actual STREQUAL expected)
    message(FATAL_ERROR "Unexpected Tree-sitter input: ${path}")
  endif()
endforeach()
set(runtime "${ANATOMIA_TS_ROOT}/runtime/lib")
set(grammar "${ANATOMIA_TS_ROOT}/cpp/src")
add_library(anatomia_runtime STATIC "${runtime}/src/lib.c")
target_include_directories(anatomia_runtime PRIVATE "${runtime}/src" PUBLIC "${runtime}/include")
# Route the reset callback through our ABI adapter, leaving both source trees intact.
set_source_files_properties("${grammar}/scanner.c" PROPERTIES COMPILE_DEFINITIONS
    "tree_sitter_cpp_external_scanner_deserialize=anatomia_cpp_deserialize")
add_library(anatomia_cpp STATIC "${grammar}/parser.c" "${grammar}/scanner.c" dag/scanner_adapter.c)
target_include_directories(anatomia_cpp PRIVATE "${grammar}")
add_library(anatomia_source STATIC dag/source.cpp dag/lookup.cpp dag/target.cpp)
target_link_libraries(anatomia_source PUBLIC anatomia_dag PRIVATE anatomia_runtime anatomia_cpp OpenSSL::Crypto)
add_executable(anatomia_anchor dag/anchor_main.cpp)
target_link_libraries(anatomia_anchor PRIVATE anatomia_source)
if(BUILD_TESTING)
  add_executable(unit_test dag/__tests__/unit.cpp)
  target_link_libraries(unit_test PRIVATE anatomia_source)
  add_test(NAME dag.unit COMMAND unit_test "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/unit.golden")
  add_executable(source_test dag/__tests__/source.cpp)
  target_link_libraries(source_test PRIVATE anatomia_source)
  foreach(suite IN ITEMS signature normalize)
    add_test(NAME dag.source_${suite} COMMAND source_test "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__" "${suite}")
  endforeach()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_executable(anatomia_repo dag/repo_main.cpp)
  target_link_libraries(anatomia_repo PRIVATE anatomia_source)
  if(BUILD_TESTING)
    set(git_fixture "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/git.sh")
    add_test(NAME dag.git COMMAND /usr/bin/env -i "ASAN_OPTIONS=detect_leaks=1:halt_on_error=1"
      "UBSAN_OPTIONS=halt_on_error=1" /bin/bash "${git_fixture}" $<TARGET_FILE:anatomia_repo>)
    add_test(NAME dag.repo COMMAND "${CMAKE_COMMAND}" -Dexe=$<TARGET_FILE:anatomia_repo>
      -P "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/repo.cmake")
  endif()
endif()

if(ANATOMIA_TYPESCRIPT)
  set(ts_src "${ANATOMIA_TS_ROOT}/ts/typescript/src")
  add_library(anatomia_ts_grammar STATIC "${ts_src}/parser.c" "${ts_src}/scanner.c")
  target_include_directories(anatomia_ts_grammar PRIVATE "${ts_src}")
  add_library(anatomia_typescript STATIC dag/typescript.cpp)
  if(ANATOMIA_TSX)
    set(tsx_src "${ANATOMIA_TS_ROOT}/ts/tsx/src")
    target_sources(anatomia_ts_grammar PRIVATE "${tsx_src}/parser.c" "${tsx_src}/scanner.c")
    target_compile_definitions(anatomia_typescript PUBLIC ANATOMIA_TSX)
  endif()
  target_link_libraries(anatomia_typescript PUBLIC anatomia_dag PRIVATE anatomia_runtime anatomia_ts_grammar OpenSSL::Crypto)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(anatomia_ts_repo dag/repo_main.cpp)
    target_compile_definitions(anatomia_ts_repo PRIVATE ANATOMIA_TS_REPO)
    target_link_libraries(anatomia_ts_repo PRIVATE anatomia_typescript)
    if(BUILD_TESTING)
      add_executable(methods_test dag/__tests__/methods.cpp)
      target_link_libraries(methods_test PRIVATE anatomia_typescript)
      add_test(NAME dag.defaults COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> defaults)
      add_test(NAME dag.rests COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> rests)
      add_test(NAME dag.flow COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> flow)
      add_test(NAME dag.loops COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> loops)
      add_test(NAME dag.constructors COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> constructors)
      add_test(NAME dag.literals COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> literals)
      add_test(NAME dag.values COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> values)
      add_test(NAME dag.records COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> records)
      add_test(NAME dag.regexes COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> regexes)
      add_test(NAME dag.members COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> members)
      add_test(NAME dag.templates COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> templates)
      add_test(NAME dag.throws COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> throws)
      add_test(NAME dag.strings COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> strings)
      add_test(NAME dag.branches COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> branches)
      add_test(NAME dag.constraints COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> constraints)
      add_test(NAME dag.compounds COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> compounds)
      add_test(NAME dag.arrays COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> arrays)
      add_test(NAME dag.objects COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> objects)
      add_test(NAME dag.aliases COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> aliases)
      add_test(NAME dag.parameters COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> $<IF:$<BOOL:${ANATOMIA_TSX}>,ON,OFF> parameters)
      add_test(NAME dag.imports COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> ${ANATOMIA_TSX})
      if(ANATOMIA_TSX)
        add_test(NAME dag.attributes COMMAND /bin/bash
          "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/imports.sh"
          $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> ON attributes)
        add_test(NAME dag.tsx COMMAND /bin/bash
          "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/methods.sh"
          $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> tsx)
      endif()
      add_test(NAME dag.heritage COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/methods.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> heritage)
      add_test(NAME dag.nested COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/methods.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test> nested)
      add_test(NAME dag.methods COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/methods.sh"
        $<TARGET_FILE:anatomia_ts_repo> $<TARGET_FILE:methods_test>)
      add_test(NAME dag.typescript COMMAND /bin/bash
        "${CMAKE_CURRENT_SOURCE_DIR}/dag/__tests__/typescript.sh" $<TARGET_FILE:anatomia_ts_repo>)
    endif()
  endif()
endif()
