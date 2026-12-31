// @spec 増分の仕組み（2 段）
#include "core/records.hpp"

#include "common/records/fields.hpp"

namespace anatomia::records::detail {
template <>
struct Labels<domains::DomainRole> {
    static constexpr auto kNames = std::to_array<std::string_view>({"semantic", "policy"});
};

template <>
struct Fields<domains::DetectionResult> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("domain", v.domain);
        io.opt("role", v.role);
        io.opt("description", v.description);
        io("implementors", v.implementors);
        io("violations", v.violations);
        io("conforms", v.conforms);
    }
};

template <>
struct Fields<spec::SpecLinkResult> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("specClauses", v.spec_clauses);
        io("links", v.links);
    }
};
} // namespace anatomia::records::detail

namespace anatomia::core::records {
namespace {
using anatomia::records::detail::decode;
using anatomia::records::detail::Writer;
using Detections = std::vector<domains::DetectionResult>;
} // namespace

Json encode(const FileNode& value) { return Writer::convert(value); }
Json encode(const FunctionNode& value) { return Writer::convert(value); }
Json encode(const Detections& value) { return Writer::convert(value); }
Json encode(const spec::SpecLinkResult& value) { return Writer::convert(value); }
std::optional<FileNode> file(const Json& data) { return decode<FileNode>(data); }
std::optional<Detections> detections(const Json& data) { return decode<Detections>(data); }
std::optional<spec::SpecLinkResult> spec_links(const Json& data) {
    return decode<spec::SpecLinkResult>(data);
}
} // namespace anatomia::core::records
