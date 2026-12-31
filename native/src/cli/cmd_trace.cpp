// @spec トレース記録
#include "cli/common_args.hpp"
#include "cli/integral_view.hpp"
#include "cli/node_files.hpp"
#include "core/analyze.hpp"
#include "dynamic/inject_cpp.hpp"
#include "dynamic/inject_csharp.hpp"
#include "dynamic/json.hpp"
#include "dynamic/record/ingest.hpp"
#include "integral/report_json.hpp"
#include "project/paths.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <utility>

namespace anatomia::cli {
namespace {
struct TraceArgs {
    // parse_common() resolves --repo and --project for with_context().
    CommonArgs target;
    bool planning = false;
    bool csharp = false;
    std::optional<std::string> out;
    std::optional<std::string> file;
    std::optional<std::string> entry;
    std::optional<std::string> scope = "function";
    bool json = false;
};
using Detections = std::vector<core::DetectionResult>;

Unexpected<Error> invalid(std::string_view what, std::string_view value,
                          std::string_view expected) {
    std::string message = "anatomia: ";
    message.append(what).append(" \"").append(value).append("\". Expected: ").append(expected);
    return Unexpected{Error{std::move(message)}};
}

Expected<TraceArgs, Error> parse_trace(Arguments args) {
    const auto next = [&args]() -> std::optional<std::string> {
        if (args.empty()) return std::nullopt;
        std::string word{args.front()};
        args = args.subspan(1);
        return word;
    };
    TraceArgs out;
    const auto action = next().value_or("");
    if (action != "plan" && action != "ingest")
        return invalid("Unknown trace action", action, "plan | ingest");
    out.planning = action == "plan";
    auto target = parse_common("trace", {});
    if (!target) return Unexpected{target.error()};
    out.target = std::move(*target);
    while (const auto flag = next()) {
        if (*flag == "--repo" || *flag == "-r") {
            out.target.repo = next().value_or(out.target.repo);
        } else if (*flag == "--project" || *flag == "-p") {
            out.target.project = next();
        } else if (*flag == "--out") {
            out.out = next();
        } else if (*flag == "--file" || *flag == "-f") {
            out.file = next();
        } else if (*flag == "--entry" || *flag == "-e") {
            out.entry = next();
        } else if (*flag == "--scope" || *flag == "-s") {
            out.scope = next();
        } else if (*flag == "--lang") {
            const auto value = next().value_or("");
            if (value != "cpp" && value != "csharp")
                return invalid("Invalid --lang", value, "cpp | csharp");
            out.csharp = value == "csharp";
        } else if (*flag == "--json" || *flag == "-j") {
            out.json = true;
        }
    }
    return out;
}

// Each domain's implementors with their source location, in detection order.
std::vector<dynamic::DomainEntryPoint> zone_points(const core::AnalysisContext& context,
                                                   const Detections& domains) {
    std::vector<dynamic::DomainEntryPoint> points;
    for (const auto& domain : domains) {
        for (const auto& anchor : domain.implementors) {
            const auto* node = context.graph.get_node(anchor);
            if (!node) continue;
            const auto& range = node->source_range;
            points.push_back({range.file_path, range.start.line, anchor, node->name});
        }
    }
    return points;
}

std::string plan_text(const TraceArgs& options, std::size_t domains, std::size_t points,
                      const std::string& header) {
    const std::string lang = options.csharp ? "csharp" : "cpp";
    auto text = "trace plan (" + lang + ") — " + std::to_string(domains) + " domains, " +
                std::to_string(points) + " zone markers\n";
    text += header.empty() ? "  (pass --out <dir> to write the runtime + patch list)\n"
                           : "  wrote " + header + " + patches.json\n";
    text += options.csharp
                ? "  define ANATOMIA_MEASUREMENT_BUILD (Unity: Scripting Define Symbols) and set "
                  "ANATOMIA_TRACE_FILE to record\n"
                  "  (call Anatomia.Trace.FrameBegin/FrameEnd around the main-loop frame)."
                : "  build the game with -DANATOMIA_MEASUREMENT_BUILD and set ANATOMIA_TRACE_FILE "
                  "to record\n"
                  "  (add ANATOMIA_FRAME_BEGIN/END around the main-loop frame).";
    return text;
}

Result plan(const TraceArgs& options, const core::AnalysisContext& context,
            const Detections& domains) {
    const auto points = zone_points(context, domains);
    const auto runtime =
        options.csharp ? dynamic::generate_c_sharp_stub(true) : dynamic::generate_cpp_header(true);
    if (!runtime) return Unexpected{Error{std::string{dynamic::to_string(runtime.error())}}};
    const auto patches =
        dynamic::patches_json(options.csharp ? dynamic::generate_c_sharp_patches(points)
                                             : dynamic::generate_cpp_patches(points));
    std::string header;
    if (options.out && !options.out->empty()) {
        header = project::path::join(*options.out,
                                     options.csharp ? "AnatomiaTrace.cs" : "anatomia_zones.h");
        const auto list = project::path::join(*options.out, "anatomia_zones.patches.json");
        const auto made = make_directory(*options.out);
        if (!made) return Unexpected{made.error()};
        const auto library = write_text(header, *runtime);
        if (!library) return Unexpected{library.error()};
        const auto saved = write_text(list, lapilli::json::stringify(patches, 2));
        if (!saved) return Unexpected{saved.error()};
    }
    if (options.json)
        return json_output({{"lang", options.csharp ? "csharp" : "cpp"},
                            {"entryPoints", points.size()},
                            {"patches", patches},
                            {"out", options.out ? Json(*options.out) : Json(nullptr)}});
    return Output{plan_text(options, domains.size(), points.size(), header)};
}

Json scenes_json(const std::vector<integral::SceneRef>& scenes) {
    auto out = Json::array();
    for (const auto& scene : scenes) {
        Json row = {{"id", scene.id}};
        if (scene.label) row["label"] = *scene.label;
        row["domains"] = scene.domains;
        out.push_back(std::move(row));
    }
    return out;
}

std::string scenes_text(const std::vector<integral::SceneRef>& scenes) {
    constexpr std::size_t kMaxScenes = 20;
    constexpr int kIdLength = 8;
    std::string text;
    for (std::size_t i = 0; i < std::min(kMaxScenes, scenes.size()); ++i) {
        const auto& scene = scenes.at(i);
        text += "\n  - " + lapilli::text::js_slice(scene.id, 0, kIdLength) + "… ";
        if (scene.label && !scene.label->empty()) text += "(" + *scene.label + ") ";
        text += "domains=[" + lapilli::text::js_join(scene.domains, ", ") + "]";
    }
    return text;
}

Result ingest(const TraceArgs& options, const core::AnalysisContext& context,
              const Detections& domains) {
    if (!options.file || options.file->empty())
        return Output{
            "usage: anatomia trace ingest --file <trace.jsonl> [--project <id>] "
            "[--entry <ref> --scope ...]",
            1};
    const auto jsonl = read_text(*options.file);
    if (!jsonl) return Unexpected{jsonl.error()};
    const auto model = dynamic::scene_model_from_trace_file(*jsonl, domains);
    if (!model) return Unexpected{Error{std::string{dynamic::to_string(model.error())}}};
    const auto& scenes = model->scenes();
    const auto heading =
        "trace ingest — " + std::to_string(scenes.size()) + " scenes from " + *options.file;
    if (options.entry && !options.entry->empty()) {
        integral::RunIntegralOptions search;
        search.scenes = &*model;
        const auto report = search_entry(context, *options.entry, options.scope,
                                         {{"climb", "scene-adjacent"}}, std::move(search));
        if (!report) return Unexpected{report.error()};
        if (options.json)
            return json_output(
                {{"scenes", scenes_json(scenes)}, {"report", integral::report_json(*report)}});
        return Output{heading + "\n" + integral_text(*report)};
    }
    if (options.json) return json_output({{"scenes", scenes_json(scenes)}});
    return Output{heading + scenes_text(scenes)};
}
} // namespace

Result cmd_trace(Arguments args) {
    const auto options = parse_trace(args);
    if (!options) return Unexpected{options.error()};
    const auto& target = options->target;
    return crash_on_error(observed("trace", {}, target.repo, target.project, [&] {
        return with_context(target, [&](const core::AnalysisContext& context) {
            Detections domains;
            for (const auto& domain : context.domains.value_or(Detections{}))
                if (!domain.implementors.empty()) domains.push_back(domain);
            return options->planning ? plan(*options, context, domains)
                                     : ingest(*options, context, domains);
        });
    }));
}
} // namespace anatomia::cli
