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

anatomia_add_library(code_checks
  code_check_cli.cpp cognitive_complexity.cpp config.cpp evidence.hpp families.cpp format.cpp
  locals.cpp matching.hpp query.hpp report.hpp rules/comment.cpp rules/complexity.cpp
  rules/declaration.cpp rules/memory.cpp rules/obfuscation.cpp rules/placement.cpp run.cpp syntax.cpp)
target_link_libraries(anatomia_code_checks PRIVATE anatomia_dag anatomia_js)
