// Domain: domain-modeling
#pragma once

#include "knowledge/error.hpp"

#include <functional>
#include <memory>
#include <string>

namespace anatomia::project {
struct Project;
} // namespace anatomia::project
namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::knowledge {

// Separate read and refresh callbacks so inspection never implicitly re-analyzes a project.
struct KnowledgeProjectPort {
    using LoadContext =
        std::function<KnowledgeResult<std::shared_ptr<const core::AnalysisContext>>()>;
    std::shared_ptr<const project::Project> project;
    LoadContext context;
    std::function<KnowledgeResult<std::string>()> fingerprint;
    LoadContext refresh;
};

} // namespace anatomia::knowledge
