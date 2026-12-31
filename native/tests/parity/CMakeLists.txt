# Compare both executables with the recorded Node entry points. The fixtures are seeded by the
# Node build, so the comparison is registered only where dist/ exists (native/README.md).
find_program(ANATOMIA_NODE node)
if(ANATOMIA_NODE AND EXISTS "${PROJECT_SOURCE_DIR}/../dist/core.js")
  foreach(part IN ITEMS cli dev web,mcp)
    string(REPLACE "," "_" name "${part}")
    add_test(NAME parity.${name}
      COMMAND "${ANATOMIA_NODE}" "${PROJECT_SOURCE_DIR}/../scripts/native/parity.mjs"
        --bin "${PROJECT_BINARY_DIR}" --only ${part}
      WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/..")
    set_tests_properties(parity.${name} PROPERTIES TIMEOUT 600 LABELS parity)
  endforeach()
endif()
