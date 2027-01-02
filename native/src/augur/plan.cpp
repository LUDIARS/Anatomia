#include "augur/plan.hpp"

#include "common/external_wait.hpp"
#include "common/js/node_path.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/process.hpp>
#include <lapilli/text.hpp>

#include <filesystem>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace anatomia::augur {
namespace {
#ifdef _WIN32
namespace path = node_path::win32;
#else
namespace path = node_path::posix;
#endif

constexpr std::string_view kDirVariable = "ANATOMIA_AUGUR_DIR";

PlanFailed not_a_plan(const PlanResult& result) {
    return {"Augur returned a response that is not JSON",
            lapilli::text::js_slice(result.out, 0, 500), result.exit_code};
}

std::string first_output(const PlanResult& result) {
    for (const auto* text : {&result.err, &result.out}) {
        auto trimmed = lapilli::text::js_trim(*text);
        if (!trimmed.empty()) return trimmed;
    }
    return "no output";
}
} // namespace

std::string resolve_augur_dir() {
    const auto env = lapilli::process::current_environment();
    const auto configured =
        lapilli::text::js_trim(lapilli::process::env_get(env, kDirVariable).value_or(""));
    const auto resolved = path::resolve(configured.empty() ? "../Augur" : configured);
    if (!resolved) throw std::runtime_error("cannot resolve the Augur directory");
    return *resolved;
}

Expected<std::string, Unavailable> resolve_augur_cli(std::string_view augur_dir) {
    std::string dir(augur_dir);
#ifdef _WIN32
    // The reported checkout uses the same separators as the resolved CLI path.
    dir = path::normalize(dir);
#endif
    auto cli = path::join(path::join(dir, "bin"), "augur.mjs");
    std::error_code error;
    if (std::filesystem::exists(lapilli::fs::from_utf8(cli), error)) return cli;
    return Unexpected(Unavailable{"Augur CLI not found at " + cli + "; set " +
                                      std::string(kDirVariable) + " to the Augur checkout",
                                  dir});
}

PlanResult spawn_augur(const std::string& cli_path, const lapilli::Json& request,
                       const SpawnOptions& options) {
    lapilli::process::Spec spec;
    spec.argv = {options.node, cli_path, "plan", "--request", "-", "--json"};
    spec.stdin_data = lapilli::json::stringify(request);
    spec.timeout = options.timeout;
    const auto run = [&] {
        const ExternalWait wait;
        return lapilli::process::run(spec);
    }();
    PlanResult result;
    result.out = lapilli::text::sanitize_utf8(run.out);
    result.err = lapilli::text::sanitize_utf8(run.err);
    if (run.spawn_error) {
        result.err = "spawn " + options.node + " " + run.spawn_error->errno_name;
    } else if (run.timed_out) {
        result.err += "\nAugur plan timed out";
    } else if (run.output_overflow) {
        result.err += "\nAugur plan wrote too much output";
    } else if (run.signal == 0) {
        result.exit_code = run.exit_code;
    }
    result.ok = run.ok();
    return result;
}

Expected<lapilli::Json, PlanError> request_augur_plan(const lapilli::Json& request,
                                                      const Runner& run) {
    PlanResult result;
    if (run) {
        result = run("", request);
    } else {
        const auto cli = resolve_augur_cli(resolve_augur_dir());
        if (!cli) return Unexpected(PlanError{cli.error()});
        result = spawn_augur(*cli, request);
    }
    if (!result.ok) {
        return Unexpected(PlanError{
            PlanFailed{"Augur plan request failed", first_output(result), result.exit_code}});
    }
    auto parsed = lapilli::json::try_parse(result.out);
    // The caller reads members of the payload, so any other JSON value is no plan either.
    if (!parsed || !parsed->is_object()) return Unexpected(PlanError{not_a_plan(result)});
    return std::move(*parsed);
}

} // namespace anatomia::augur
