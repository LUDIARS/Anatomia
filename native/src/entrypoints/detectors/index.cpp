#include "entrypoints/detectors/index.hpp"

#include "entrypoints/detectors/cli_command.hpp"
#include "entrypoints/detectors/event_handler.hpp"
#include "entrypoints/detectors/explicit.hpp"
#include "entrypoints/detectors/framework_lifecycle.hpp"
#include "entrypoints/detectors/http_route.hpp"
#include "entrypoints/detectors/process_main.hpp"
#include "entrypoints/detectors/scheduled.hpp"
#include "entrypoints/detectors/screen.hpp"
namespace anatomia::entrypoints {
const std::array<Detector, 9> detectors{
    detect_explicit_config, detect_explicit_annotation, detect_process_main,
    detect_http_route,      detect_cli_command,         detect_event_handler,
    detect_scheduled,       detect_framework_lifecycle, detect_screen};
} // namespace anatomia::entrypoints
