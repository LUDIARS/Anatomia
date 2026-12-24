add_library(anatomia_entrypoints INTERFACE)
target_link_libraries(anatomia_entrypoints INTERFACE ludiars_cxx_usage anatomia_types anatomia_screens)
target_sources(anatomia_entrypoints INTERFACE FILE_SET HEADERS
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
    symbols.hpp
    types.hpp)
