#include "knowledge/base/okf_parser.hpp"

#include "common/js/node_path.hpp"
#include "common/js/object.hpp"
#include "common/js/regex.hpp"
#include "common/js/text.hpp"
#include "knowledge/base/identity.hpp"

#include <lapilli/budget.hpp>
#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>
#include <lapilli/url.hpp>

#include <lorica/byte_view.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <map>
#include <set>
#include <span>
#include <stdexcept>
#include <utility>
namespace anatomia::knowledge {
namespace {
#ifdef _WIN32
namespace path = node_path::win32;
#else
namespace path = node_path::posix;
#endif
namespace text = lapilli::text;
using text::js_trim;
using Strings = std::vector<std::string>;
using Lines = std::span<const std::string>;
using Kind = SpecClause::UnitKind;
using Route = ParsedOkfDocument::Route;
constexpr std::size_t kMaxInput = 0x1fffffe8;
template <class T, class E>
T unwrap_result(Expected<T, E> result) {
    if (!result) {
        if constexpr (std::is_same_v<E, js::RegexError>)
            throw std::runtime_error(result.error().message);
        else
            throw std::runtime_error(std::string(to_string(result.error())));
    }
    return std::move(*result);
}
auto match_pattern(std::string_view value, std::string_view pattern, std::string_view flags = "") {
    return unwrap_result(unwrap_result(js::Regex::compile(pattern, flags)).exec(value));
}
bool test_pattern(std::string_view value, std::string_view pattern, std::string_view flags = "") {
    return unwrap_result(unwrap_result(js::Regex::compile(pattern, flags)).test(value));
}
std::string captured_text(const js::RegexMatch& found, std::size_t index = 0) {
    return text::to_utf8(found.captures.at(index).value_or(u""));
}
std::string replace_whitespace(std::string_view value, std::string_view replacement) {
    return text::to_utf8(unwrap_result(
        unwrap_result(js::Regex::compile(R"(\s+)", "g")).replace(value, replacement)));
}
std::string text_digest(std::string_view input) {
    try {
        return "sha256:" + lapilli::crypto::sha256_hex(input);
    } catch (const std::exception& error) {
        throw OkfDiagnostic{OkfError::DigestFailed, error.what()};
    }
}
// Use JS array coercion for inline lists and type diagnostics.
std::string scalar_string(const Json& item) {
    if (item.is_string()) return item.get<std::string>();
    if (item.is_object()) return "[object Object]";
    if (item.is_number()) return lapilli::json::number_to_js_string(item.get<double>());
    if (!item.is_array()) return lapilli::json::stringify(item);
    Strings parts;
    for (const auto& value : item) parts.push_back(value.is_null() ? "" : scalar_string(value));
    return text::js_join(parts, ",");
}
// Quoted scalars bypass boolean, null and decimal coercion.
Json parse_atom(const std::string& value) {
    Json result = value;
    if ((value.starts_with('"') && value.ends_with('"')) ||
        (value.starts_with('\'') && value.ends_with('\'')))
        result = value.size() == 1 ? "" : value.substr(1, value.size() - 2);
    else if (value == "true" || value == "false")
        result = value == "true";
    else if (value == "null")
        result = nullptr;
    else if (test_pattern(value, R"(^-?\d+(?:\.\d+)?$)"))
        result = std::strtod(value.c_str(), nullptr);
    return result;
}
Json parse_scalar(std::string value) {
    value = js_trim(value);
    bool array = false;
    // Single-element nested lists stringify their interior at every level. Avoid recursive descent.
    while (value.starts_with('[') && value.ends_with(']')) {
        array = true;
        value = value.substr(1, value.size() - 2);
        if (value.contains(',')) {
            auto result = Json::array();
            for (const auto& part : text::js_split(value, ",")) {
                const auto item = scalar_string(parse_scalar(part));
                if (!item.empty()) result.push_back(item);
            }
            return result;
        }
        value = js_trim(value);
    }
    const auto result = parse_atom(value);
    if (!array) return result;
    const auto item = scalar_string(result);
    return item.empty() ? Json::array() : Json::array({item});
}
struct Frontmatter {
    Json data = Json::object();
    std::size_t start = 0;
};
struct Fields {
    struct Level {
        std::size_t indent;
        Json* object;
    };
    std::vector<Level> stack;
    std::optional<Level> pending;
    bool parse_item(const std::string& line, std::size_t indent) {
        if (!pending || indent <= pending->indent) return false;
        const auto found = match_pattern(line, R"(^-\s+(.+)$)");
        if (!found) return false;
        pending->object->push_back(parse_scalar(captured_text(*found)));
        return true;
    }
    // Use indentation to close objects and associate list items with their pending parent.
    void read_fields(Lines lines, Json& root) {
        for (std::size_t index = 1; index + 1 < lines.size(); ++index) {
            const auto& raw = lines[index];
            const auto line = js_trim(raw);
            if (line.empty() || line.starts_with('#')) continue;
            const auto indent = text::js_length(raw) - text::js_length(text::js_trim_start(raw));
            if (parse_item(line, indent)) continue;
            const auto field = match_pattern(line, R"(^([^:]+):(?:\s*(.*))?$)");
            if (!field) continue;
            assign_field(*field, root, indent, lines[index + 1]);
        }
    }
    void assign_field(const js::RegexMatch& field, Json& root, std::size_t indent,
                      std::string_view next) {
        pending.reset();
        while (!stack.empty() && indent <= stack.back().indent) stack.pop_back();
        auto& owner = stack.empty() ? root : *stack.back().object;
        auto& slot = owner[js_trim(captured_text(field))];
        const auto rest = captured_text(field, 1);
        if (!rest.empty())
            slot = parse_scalar(rest);
        else if (js_trim(next).starts_with("- ")) {
            slot = Json::array();
            pending = Level{indent, &slot};
        } else {
            slot = Json::object();
            stack.push_back({indent, &slot});
        }
    }
};
Frontmatter parse_frontmatter(Lines lines) {
    Frontmatter result;
    if (lines.empty() || js_trim(lines.front()) != "---") return result;
    for (std::size_t index = 1; index < lines.size(); ++index) {
        if (js_trim(lines[index]) != "---") continue;
        result.start = index + 1;
        Fields{}.read_fields(lines.first(result.start), result.data);
        js::order_keys(result.data);
        break;
    }
    return result;
}
std::optional<std::string> string_field(const Json& object, std::string_view key,
                                        bool trim = false) {
    const auto item = object.find(key);
    if (item == object.end() || !item->is_string()) return {};
    const auto value = item->get<std::string>();
    if (!trim) return value;
    const auto clean = js_trim(value);
    if (clean.empty()) return {};
    return clean;
}
// Keep string array members verbatim. A standalone string is trimmed.
Strings profile_refs(const Json& object, std::string_view key) {
    Strings result;
    if (const auto value = string_field(object, key, true))
        result.push_back(*value);
    else if (const auto item = object.find(key); item != object.end() && item->is_array()) {
        for (const auto& part : *item)
            if (part.is_string()) result.push_back(part.get<std::string>());
    }
    return result;
}
OkfProfile parse_profile(Json raw, const std::string& file) {
    OkfProfile result;

    if (const auto type = string_field(raw, "type")) {
        constexpr std::array<std::string_view, 6> kTypes{"data", "feature", "interface",
                                                         "plan", "setup",   "test"};
        const auto found = std::ranges::find(kTypes, *type);
        if (found != kTypes.end())
            result.type = static_cast<OkfProfile::Type>(found - kTypes.begin());
    }
    if (!result.type && raw.contains("x-anatomia") && raw.contains("type"))
        throw OkfDiagnostic{
            OkfError::InvalidType,
            "unsupported AIFormat type: " + scalar_string(raw.at("type")) + " (" + file + ")"};
    result.title = string_field(raw, "title");
    result.service = string_field(raw, "service");
    result.domain = string_field(raw, "domain");
    result.status = string_field(raw, "status");
    const auto extension = raw.value("x-anatomia", Json::object());
    result.anatomia = {string_field(extension, "kind", true).value_or("specification"),
                       string_field(extension, "id", true),
                       extension.contains("generated") && extension.at("generated") == true,
                       profile_refs(extension, "domain-refs"),
                       profile_refs(extension, "symbol-refs")};
    result.raw = std::move(raw);
    return result;
}
std::string posix_path(std::string input) {
    std::ranges::replace(input, '\\', '/');
    return input;
}
bool within_root(const std::string& file, const std::optional<std::string>& root) {
    if (!root || root->empty()) return false;
    const auto normalize = [](std::string_view input) {
        return unwrap_result(js::to_lower(posix_path(unwrap_result(path::resolve(input)))));
    };
    const auto child = unwrap_result(path::relative(normalize(*root), normalize(file)));
    return !child.starts_with("..") && !path::is_absolute(child);
}
// Enforce typed roots before allowing the generated-document override.
Route classify_route(const std::string& file, const OkfProfile::Extension& info,
                     const OkfParserOptions& options) {
    if (within_root(file, options.domain_root) && info.kind != "domain")
        throw OkfDiagnostic{OkfError::DomainKindMismatch,
                            "domain root document must use x-anatomia.kind: domain (" + file + ")"};
    if (within_root(file, options.annotation_root) && info.kind != "scene-annotation")
        throw OkfDiagnostic{
            OkfError::AnnotationKindMismatch,
            "annotation root document must use x-anatomia.kind: scene-annotation (" + file + ")"};
    if (info.generated || within_root(file, options.generated_root)) return Route::Generated;
    if (info.kind == "domain") return Route::Domain;
    if (info.kind == "scene") return Route::Scene;
    if (info.kind == "scene-annotation") return Route::SceneAnnotation;
    return Route::AuthoredSpec;
}
struct Label {
    std::string value;
    std::optional<std::string> id;
};
Label parse_label(std::string_view input) {
    if (const auto prefix = match_pattern(input, R"(^\s*\[id:\s*([^\]]+)\]\s*)", "i"))
        return {js_trim(input.substr(text::to_utf8(prefix->text).size())),
                js_trim(captured_text(*prefix))};
    if (const auto suffix = match_pattern(input, R"(\s*\{#([A-Za-z0-9._~-]+)\}\s*$)"))
        return {js_trim(input.substr(0, input.size() - text::to_utf8(suffix->text).size())),
                captured_text(*suffix)};
    return {js_trim(input), {}};
}
SpecClause::Modality detect_modality(std::string_view value) {
    using Mode = SpecClause::Modality;
    if (test_pattern(value, R"(\b(?:must not|shall not)\b|禁止|してはならない)", "i"))
        return Mode::MustNot;
    if (test_pattern(value, R"(\b(?:must|shall|required)\b|必須|しなければならない)", "i"))
        return Mode::Must;
    if (test_pattern(value, R"(\bshould\b|推奨|すべき)", "i")) return Mode::Should;
    if (test_pattern(value, R"(\bmay\b|できる|任意)", "i")) return Mode::May;
    return Mode::Descriptive;
}
Strings extract_references(std::string_view value) {
    Strings result;
    std::set<std::string> seen;
    for (const auto* pattern : {R"(`([^`\n]+)`)", R"(@implements\s+([A-Za-z0-9:./#_~-]+))"}) {
        auto expression = unwrap_result(js::Regex::compile(pattern, "g"));
        while (const auto found = unwrap_result(expression.exec(value))) {
            auto item = captured_text(*found);
            if (seen.insert(item).second) result.push_back(std::move(item));
        }
    }
    return result;
}
std::string heading_slug(std::string_view value) {
    const auto normalized =
        unwrap_result(js::to_lower(js_trim(unwrap_result(js::normalize_nfkc(value)))));
    return lapilli::url::encode_uri_component(
        normalized.empty() ? "root" : replace_whitespace(normalized, "-"));
}
struct Section {
    std::array<std::optional<std::string>, 6> headings;
    std::string heading;
    std::string address;
    std::size_t line = 0;
    std::optional<std::string> pending;
    bool empty = false;
    void enter_section(std::size_t depth, Label title, std::size_t start) {
        headings.at(depth - 1) = std::move(title.value);
        Strings titles;
        Strings slugs;
        for (std::size_t i = 0; i < headings.size(); ++i) {
            if (i >= depth) headings[i].reset();
            if (!headings[i]) continue;
            titles.push_back(*headings[i]);
            if (!headings[i]->empty()) slugs.push_back(heading_slug(*headings[i]));
        }
        heading = text::js_join(titles, " / ");
        address = text::js_join(slugs, "/");
        line = start;
        pending = std::move(title.id);
        empty = true;
    }
};
struct Units {
    ParsedOkfDocument& doc;
    Lines lines;
    std::size_t index;
    Section section{};
    std::map<std::string, std::size_t> counts{};
    Strings headers{};
    void add_unit(Kind kind, Label content, std::size_t start, std::size_t end) {
        constexpr std::array<std::string_view, 6> kNames{
            "heading", "paragraph", "list-item", "table-row", "definition", "code-reference"};
        const auto base = (section.address.empty() ? "root" : section.address) + "/" +
                          std::string(kNames.at(static_cast<std::size_t>(kind)));
        const auto address = base + "[" + std::to_string(counts[base]++) + "]";
        const auto id = content.id.value_or(section.pending.value_or(""));
        SpecClause clause;
        clause.id = id.contains(':') ? id : doc.document_id + "#" + (id.empty() ? address : id);
        clause.document_id = doc.document_id;
        clause.explicit_id = !id.empty();
        clause.source_file = doc.source_file;
        clause.heading = section.heading;
        clause.text = js_trim(content.value);
        clause.unit_kind = kind;
        clause.structural_address = address;
        clause.source_lines = SpecClause::SourceLines{start, end};
        clause.revision_hash = text_digest(js_trim(replace_whitespace(clause.text, " ")));
        clause.modality = detect_modality(clause.text);
        clause.domain_refs = doc.profile.anatomia.domain_refs;
        clause.symbol_refs = doc.profile.anatomia.symbol_refs;
        clause.code_references = extract_references(clause.text);
        clause.provenance = SpecClause::Provenance{doc.source_revision};
        doc.clauses.push_back(std::move(clause));
        section.pending.reset();
        section.empty = false;
    }
    void finish_heading() {
        if (section.empty && !section.heading.empty())
            add_unit(Kind::Heading, {text::js_split(section.heading, " / ").back(), {}},
                     section.line, section.line);
    }
    void parse_fence() {
        const auto start = index + 1;
        Strings body{lines[index++]};
        while (index < lines.size()) {
            body.push_back(lines[index++]);
            if (text::js_trim_start(body.back()).starts_with("```")) break;
        }
        add_unit(Kind::CodeReference, {text::js_join(body, "\n"), {}}, start, index);
    }
    static bool is_table_row(std::string_view line) {
        return line.starts_with('|') && line.ends_with('|');
    }
    // The separator consumes the heading row. Later rows borrow column names by position.
    bool parse_table(const std::string& line) {
        if (!is_table_row(line)) return false;
        auto cells = text::js_split(line.substr(1, line.size() - 2), "|");
        for (auto& cell : cells) cell = js_trim(cell);
        if (index + 1 < lines.size() &&
            test_pattern(lines[index + 1], R"(^\s*\|?(?:\s*:?-+:?\s*\|)+\s*$)")) {
            headers = std::move(cells);
            index += 2;
            return true;
        }
        if (headers.empty()) return false;
        Strings values;
        for (std::size_t i = 0; i < headers.size(); ++i)
            values.push_back(headers[i] + ": " + (i < cells.size() ? cells[i] : ""));
        ++index;
        add_unit(Kind::TableRow, parse_label(text::js_join(values, "; ")), index, index);
        return true;
    }
    // Collect continuation lines without consuming the next list, heading, fence or table.
    void parse_block(const std::string& line) {
        const auto list = match_pattern(line, R"(^\s*(?:[-*+] |\d+[.)] )(.*)$)");
        if (!list) {
            if (parse_table(js_trim(line))) return;
            if (const auto definition = match_pattern(line, R"(^\s*([^:]{1,120})\s+::?\s+(.+)$)")) {
                ++index;
                add_unit(Kind::Definition,
                         parse_label(js_trim(captured_text(*definition)) + ": " +
                                     js_trim(captured_text(*definition, 1))),
                         index, index);
                return;
            }
        }
        const auto start = index + 1;
        Strings value{list ? captured_text(*list) : js_trim(line)};
        ++index;
        while (index < lines.size()) {
            const auto& next = lines[index];
            if (test_pattern(next, R"(^\s*(?:[-*+] |\d+[.)] ))")) break;
            const auto clean = js_trim(next);
            if (list ? !test_pattern(next, R"(^\s{2,}\S)")
                     : (clean.empty() || test_pattern(next, R"(^(#{1,6})\s+)") ||
                        clean.starts_with("```") || is_table_row(clean)))
                break;
            value.push_back(clean);
            ++index;
        }
        add_unit(list ? Kind::ListItem : Kind::Paragraph, parse_label(text::js_join(value, "\n")),
                 start, index);
    }
    void collect_units() {
        while (index < lines.size()) {
            const auto& line = lines[index];
            if (const auto heading = match_pattern(line, R"(^(#{1,6})\s+(.+?)\s*$)")) {
                finish_heading();
                section.enter_section(captured_text(*heading).size(),
                                      parse_label(captured_text(*heading, 1)), index + 1);
                headers.clear();
                ++index;
            } else if (text::js_trim_start(line).starts_with("```"))
                parse_fence();
            else if (js_trim(line).empty()) {
                headers.clear();
                ++index;
            } else
                parse_block(line);
        }
        finish_heading();
    }
};
// Charge the byte limit before converting CR and CRLF to LF for the revision digest.
std::string normalize_content(std::string_view content) {
    const auto bytes = std::as_bytes(std::span(content));
    const auto view = lorica::byte_view::make(bytes.data(), bytes.size(), kMaxInput);
    if (!view) throw lapilli::BudgetExceeded("Invalid string length");
    lapilli::Budget budget(lapilli::byte_limits(kMaxInput), "OKF");
    budget.charge(view->size());
    std::string result;
    result.reserve(view->size());
    bool cr = false;
    for (const char ch : content) {
        if (!cr || ch != '\n') result += ch == '\r' ? '\n' : ch;
        cr = ch == '\r';
    }
    return result;
}
} // namespace
std::string_view to_string(OkfError error) noexcept {
    switch (error) {
        case OkfError::ReadFailed: return "read failed";
        case OkfError::InvalidType: return "unsupported AIFormat type";
        case OkfError::DomainKindMismatch:
            return "domain root document must use x-anatomia.kind: domain";
        case OkfError::AnnotationKindMismatch:
            return "annotation root document must use x-anatomia.kind: scene-annotation";
        case OkfError::IdentityFailed: return "identity failed";
        case OkfError::DigestFailed: return "digest failed";
        case OkfError::DecodeFailed: return "decode failed";
    }
    return {};
}
// Resolve provenance and routing before extracting clauses from authored text only.
Expected<ParsedOkfDocument, OkfDiagnostic> parse_okf_content(
    std::string_view content, std::string_view file_path,
    const OkfParserOptions& options) noexcept {
    try {
        const auto normalized = normalize_content(content);
        const auto lines = text::js_split(normalized, "\n");
        auto fields = parse_frontmatter(lines);
        const std::string file(file_path);
        ParsedOkfDocument doc;
        doc.profile = parse_profile(std::move(fields.data), file);
        doc.source_file = options.source_file.value_or(file);
        doc.source_revision = text_digest(normalized);
        const auto project = normalize_id_segment(
            options.project_id.value_or(doc.profile.service.value_or("project")), "project");
        if (!project)
            return Unexpected(
                OkfDiagnostic{OkfError::IdentityFailed, std::string(to_string(project.error()))});
        doc.explicit_document_id = doc.profile.anatomia.id.has_value();
        if (doc.explicit_document_id)
            doc.document_id = *doc.profile.anatomia.id;
        else {
            const auto id = provisional_entity_id(KnowledgeNodeKind::SpecDocument, *project,
                                                  posix_path(doc.source_file));
            if (!id)
                return Unexpected(
                    OkfDiagnostic{OkfError::IdentityFailed, std::string(to_string(id.error()))});
            doc.document_id = *id;
        }
        doc.route = classify_route(file, doc.profile.anatomia, options);
        if (doc.route == Route::AuthoredSpec) Units{doc, lines, fields.start}.collect_units();
        return doc;
    } catch (const OkfDiagnostic& error) {
        return Unexpected(error);
    } catch (const std::exception& error) {
        return Unexpected(OkfDiagnostic{OkfError::DecodeFailed, error.what()});
    }
}
Expected<ParsedOkfDocument, OkfDiagnostic> parse_okf_file(
    std::string_view file_path, const OkfParserOptions& options) noexcept {
    try {
        const auto input = lapilli::fs::read_file(lapilli::fs::from_utf8(file_path), kMaxInput);
        if (input.status != lapilli::fs::ReadStatus::ok) {
            auto message =
                input.status == lapilli::fs::ReadStatus::missing
                    ? "ENOENT: no such file or directory, open '" + std::string(file_path) + "'"
                    : input.error;
            return Unexpected(OkfDiagnostic{OkfError::ReadFailed, std::move(message)});
        }
        return parse_okf_content(text::sanitize_utf8(input.bytes), file_path, options);
    } catch (const std::exception& error) {
        return Unexpected(OkfDiagnostic{OkfError::ReadFailed, error.what()});
    }
}
} // namespace anatomia::knowledge
