// Domain: deterministic-cache
#pragma once

#include "common/types.hpp"

#include <optional>
#include <string>

namespace anatomia::providers {

// Optional usage and exit observations for one invocation, including explicit nulls.
struct ConcordiaCostOneShot {
    enum class Status { Ok, Error, Timeout, Unknown };
    std::string service;
    std::string provider;
    std::string command;
    OptionalNullable<std::string> model;
    OptionalNullable<std::string> cwd;
    std::string prompt;
    Status status = Status::Unknown;
    OptionalNullable<double> exit_code;
    OptionalNullable<double> duration_ms;
    std::optional<double> input_tokens;
    std::optional<double> output_tokens;
    std::optional<double> total_tokens;
    std::optional<double> cost_usd;
    std::optional<Json> metadata;
};

// Best effort. Neither delivery nor fallback queue errors affect the caller.
void report_concordia_cost_one_shot(const ConcordiaCostOneShot& payload);

} // namespace anatomia::providers
