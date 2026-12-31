#include "context/load_context.hpp"
#include "dynamic/inject_cpp.hpp"
#include "dynamic/inject_csharp.hpp"

#include <lapilli/test/check.hpp>

#include <fstream>
#include <iterator>

namespace anatomia::dynamic {
namespace {

Json read_golden(const std::string& name) {
    std::ifstream input("07/" + name + ".json", std::ios::binary);
    LAPILLI_CHECK(input.is_open());
    return lapilli::json::parse(std::string{std::istreambuf_iterator<char>{input}, {}});
}

Json patches(const std::vector<InjectionPatch>& plan) {
    auto out = Json::array();
    for (const auto& item : plan)
        out.push_back({{"filePath", item.file_path}, {"line", item.line}, {"code", item.code}});
    return out;
}

constexpr auto kRuntime = "enabled and disabled runtime bytes and both frame precisions";
LAPILLI_TEST(kRuntime) {
    const auto golden = read_golden("runtime");
    for (const auto enabled : {true, false}) {
        const auto cpp = generate_cpp_header(enabled);
        const auto cs = generate_c_sharp_stub(enabled);
        LAPILLI_CHECK(cpp && cs);
        LAPILLI_CHECK_EQ(*cpp, golden.at(enabled ? "enabled" : "disabled").get<std::string>());
        LAPILLI_CHECK_EQ(*cs, golden.at(enabled ? "csharp" : "csharpOff").get<std::string>());
    }
    const std::vector<MainLoopCandidate> candidates{
        {"loop.cpp", 6, 9, "main", {"runner"}, MainLoopCandidate::Precision::LoopBody},
        {"loop.cpp", 4, 11, "main", {"runner"}, MainLoopCandidate::Precision::Function}};
    LAPILLI_CHECK(patches(generate_frame_marker_patches(candidates)) == golden.at("markers"));
}

constexpr auto kPatches = "C++ and C# insertion text and location for every context anchor";
LAPILLI_TEST(kPatches) {
    for (const std::string name : {"market", "recovery"}) {
        const auto ctx = tests::context::load_context("context/" + name + ".json");
        LAPILLI_CHECK(ctx);
        std::vector<DomainEntryPoint> points;
        for (const auto& fn : ctx->functions) {
            if (fn.id)
                points.push_back(
                    {fn.source_range.file_path, fn.source_range.start.line + 1, *fn.id, fn.name});
        }
        const auto expected = read_golden("trace-" + name);
        LAPILLI_CHECK(!points.empty());
        LAPILLI_CHECK(patches(generate_cpp_patches(points)) == expected.at("cpp"));
        LAPILLI_CHECK(patches(generate_c_sharp_patches(points)) == expected.at("cs"));
    }
}
} // namespace
} // namespace anatomia::dynamic
