add_library(anatomia_code_checks_headers INTERFACE)
target_link_libraries(anatomia_code_checks_headers INTERFACE
  ludiars_cxx_usage anatomia_types)
target_sources(anatomia_code_checks_headers INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    code_check_cli.hpp
    cognitive_complexity.hpp
    config.hpp
    families.hpp
    format.hpp
    locals.hpp
    rules/comment.hpp
    rules/complexity.hpp
    rules/declaration.hpp
    rules/memory.hpp
    rules/obfuscation.hpp
    rules/placement.hpp
    run.hpp
    syntax.hpp
    types.hpp
)
