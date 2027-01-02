# Keep the external-byte boundary and the reset adapter on the stricter sanitizer profile.
add_library(anatomia_dag_input OBJECT parser.cpp scanner_adapter.c)
anatomia_configure_target(anatomia_dag_input)
set_target_properties(anatomia_dag_input PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS OFF)
target_link_libraries(anatomia_dag_input PRIVATE anatomia_types tree_sitter_runtime)
ludiars_cxx_enable_strict_warnings(anatomia_dag_input)
if(LUDIARS_CXX_SANITIZE STREQUAL "asan-ubsan")
  ludiars_cxx_enable_sanitizers(anatomia_dag_input IMPLICIT_CONVERSION UNSIGNED_INTEGER_OVERFLOW)
endif()

# Store the input and grammar objects in the same archive as the common AST indexes.
anatomia_add_library(dag
  ast_utils.hpp context_labels.cpp diff.cpp extract.cpp freeze.cpp hash.cpp
  measure.cpp merkle.cpp normalize.cpp script_types.cpp tree_links.cpp tree_links.hpp)
target_sources(anatomia_dag PRIVATE $<TARGET_OBJECTS:tree_sitter_runtime>)
target_link_libraries(anatomia_dag PRIVATE anatomia_dag_input tree_sitter_cpp
  tree_sitter_c_sharp tree_sitter_typescript tree_sitter_tsx)
target_sources(anatomia_dag PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES context_labels.hpp diff.hpp error.hpp extract.hpp freeze.hpp hash.hpp
        measure.hpp merkle.hpp normalize.hpp parser.hpp script_types.hpp)
