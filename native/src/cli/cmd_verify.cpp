// @spec verify — 5 ゲート検証パイプライン
#include "cli/common_args.hpp"
#include "common/js/node_path.hpp"
#include "common/json_records.hpp"
#include "core/analyze.hpp"
#include "core/verdict.hpp"
#include "supply/plan/store.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>

#include <stdio.h>
#endif

namespace anatomia::cli {
namespace {
Expected<std::string, Error> read_input(const std::optional<std::string>& source) {
    if (source.value_or("-") == "-") {
#ifdef _WIN32
        // Carriage returns take part in the changed code.
        if (_setmode(_fileno(stdin), _O_BINARY) == -1)
            return Unexpected{Error{"cannot read stdin"}};
#endif
        return lapilli::text::sanitize_utf8(
            std::string{std::istreambuf_iterator<char>{std::cin}, {}});
    }
    const auto file = lapilli::fs::read_file(lapilli::fs::from_utf8(*source), lapilli::unlimited);
    switch (file.status) {
        case lapilli::fs::ReadStatus::ok: return lapilli::text::sanitize_utf8(file.bytes);
        case lapilli::fs::ReadStatus::missing: {
            auto path = *source;
#ifdef _WIN32
            // Node reports the resolved path when the Windows file open fails.
            if (auto resolved = node_path::win32::resolve(path)) path = std::move(*resolved);
#endif
            return Unexpected{Error{"ENOENT: no such file or directory, open '" + path + "'"}};
        }
        default: break;
    }
    if (file.error.ends_with("is a directory"))
        return Unexpected{Error{"EISDIR: illegal operation on a directory, read"}};
    return Unexpected{Error{file.error}};
}

// The plan which the diff is checked against. Verifying without the requested gate would hide
// a missing plan, so that is an error.
Expected<std::optional<supply::Plan>, Error> requested_plan(const CommonArgs& args,
                                                            const std::string& repo) {
    if (!args.plan_path) return std::optional<supply::Plan>{};
    std::string file = *args.plan_path;
    if (file.empty()) {
        const auto latest = supply::latest_plan_file(repo);
        if (!latest) return Unexpected{Error{latest.error().message}};
        if (!*latest)
            return Unexpected{Error{"--plan was given but " + repo + " has no plan under " +
                                    std::string{supply::kPlanDirRel} +
                                    "; run `anatomia plan --task ...` first."}};
        file = **latest;
    }
    auto plan = supply::load_plan(file);
    if (!plan) return Unexpected{Error{plan.error().message}};
    return std::optional{std::move(*plan)};
}

// The part of a plan for several repositories which applies to this checkout.
Expected<std::string, Error> plan_repo(const CommonArgs& args, const supply::Plan& plan) {
    if (plan.stored_for_repo && !plan.stored_for_repo->empty()) return *plan.stored_for_repo;
    if (args.project && !args.project->empty() &&
        std::ranges::find(plan.repos, *args.project) != plan.repos.end())
        return *args.project;
    if (plan.repos.size() == 1) return plan.repos.front();
    return Unexpected{
        Error{"cross-repo plan has no repository identity; use the copy saved in "
              "the target repo or pass --project"}};
}

std::string format(const Verdict& verdict) {
    const auto status = [](bool pass) { return pass ? "PASS" : "FAIL"; };
    std::string text = status(verdict.pass);
    for (const auto& gate : verdict.gates) {
        text.append("\n  [").append(status(gate.pass)).append("] ");
        text.append(records::name(gate.gate));
        if (gate.suggestion && !gate.suggestion->empty()) text.append(" -- " + *gate.suggestion);
    }
    if (verdict.suggestion && !verdict.suggestion->empty())
        text.append("\n\n" + *verdict.suggestion);
    return text;
}

Result run(const CommonArgs& args, const core::AnalysisContext& ctx) {
    const auto diff = read_input(args.diff);
    if (!diff) return Unexpected{diff.error()};
    const auto plan = requested_plan(args, ctx.repo_path);
    if (!plan) return Unexpected{plan.error()};
    core::VerifyOptions options;
    if (*plan) {
        const auto repo = plan_repo(args, **plan);
        if (!repo) return Unexpected{repo.error()};
        options.plan = &**plan;
        options.plan_repo = *repo;
    }
    const auto verdict = core::build_verdict(ctx, *diff, args.file, options);
    if (!verdict) return Unexpected{Error{verdict.error().message}};
    // Hooks and review tools read the exit status rather than the text.
    const auto code = verdict->pass ? 0 : 1;
    if (args.json) return json_output(records::encode(*verdict), code);
    return Output{format(*verdict), code};
}
} // namespace

Result cmd_verify(Arguments args) {
    const auto parsed = parse_common("verify", args);
    if (!parsed) return Unexpected{parsed.error()};
    return observed("verify", {}, parsed->repo, parsed->project, [&] {
        return with_context(*parsed,
                            [&](const core::AnalysisContext& ctx) { return run(*parsed, ctx); });
    });
}
} // namespace anatomia::cli
