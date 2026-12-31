anatomia_add_library(entrypoints coloring.cpp definition.cpp definition.hpp symbols.cpp config.cpp derive.cpp json.cpp detect.cpp context.cpp names.hpp detectors/evidence.hpp
  detectors/cli_command.cpp detectors/event_handler.cpp detectors/explicit.cpp
  detectors/framework_lifecycle.cpp detectors/http_route.cpp detectors/index.cpp
  detectors/process_main.cpp detectors/scan.cpp detectors/scheduled.cpp detectors/screen.cpp)
target_link_libraries(anatomia_entrypoints PUBLIC anatomia_screens PRIVATE anatomia_frameworks anatomia_js Lapilli::crypto)
target_sources(anatomia_entrypoints PUBLIC FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    coloring.hpp
    config.hpp
    context.hpp
    derive.hpp
    detect.hpp
    detectors/cli_command.hpp
    detectors/event_handler.hpp
    detectors/explicit.hpp
    detectors/framework_lifecycle.hpp
    detectors/http_route.hpp
    detectors/index.hpp
    detectors/process_main.hpp
    detectors/scan.hpp
    detectors/scheduled.hpp
    detectors/screen.hpp
    detectors/types.hpp
    entrypoints_cli.hpp
    json.hpp
    symbols.hpp
    types.hpp)
target_link_libraries(anatomia_entrypoints PRIVATE anatomia_graph)
