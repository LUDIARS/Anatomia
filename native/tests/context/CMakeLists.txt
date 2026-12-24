# Test support only. Never link the golden reader into either product executable.
add_library(anatomia_test_context STATIC load_context.cpp files.cpp graph.cpp domains.cpp spec.cpp)
anatomia_configure_target(anatomia_test_context)
ludiars_cxx_enable_strict_warnings(anatomia_test_context)
target_link_libraries(anatomia_test_context PUBLIC anatomia_types)
target_sources(anatomia_test_context PUBLIC FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/tests" "${PROJECT_SOURCE_DIR}/src"
  FILES load_context.hpp
        ../../src/graph/build.hpp ../../src/graph/in_memory.hpp ../../src/graph/query.hpp
        ../../src/graph/type_resolve.hpp ../../src/core/analyze.hpp
        ../../src/project/profile.hpp ../../src/project/manager.hpp ../../src/project/types.hpp)

anatomia_add_test(load_context DOMAIN context LINK anatomia_test_context)
set_tests_properties(context.load_context PROPERTIES
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/context")
