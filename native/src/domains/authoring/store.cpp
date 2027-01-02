#include "common/js/text.hpp"
#include "domains/authoring/document.hpp"
#include "domains/core/assignment.hpp"
#include "domains/core/regex_source.hpp"
#include "project/paths.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>

namespace anatomia::domains {
namespace {
namespace fs = std::filesystem;
using authoring::failure;
using lapilli::fs::from_utf8;
using lapilli::fs::to_utf8;
using Error = AuthoringError;
using Names = std::vector<std::string>;
using Docs = std::vector<EditableDomainDef>;
struct Document {
    std::string path;
    bool array;
    Docs rows;
};
AuthoringResult<Document> read_document(const std::string& path) {
    const auto bytes =
        lapilli::text::sanitize_utf8(lapilli::fs::read_file_or_throw(from_utf8(path), 0x7fffffff));
    auto value = lapilli::json::try_parse(bytes);
    if (!value) return failure(Error::InvalidInput, "invalid JSON in " + path);
    Document result{path, value->is_array(), {}};
    if (!result.array) *value = Json::array({*value});
    for (const auto& item : *value) {
        auto row = authoring::decode_document(item);
        if (!row && row.error().code == Error::InvalidName) return Unexpected{row.error()};
        if (!row) return failure(Error::InvalidInput, "invalid domain def in " + path);
        result.rows.push_back(std::move(*row));
    }
    return result;
}
AuthoringResult<std::vector<Document>> load_documents(std::string_view dir, bool skip) {
    const auto paths = editable_domain_document_paths(dir);
    if (!paths) return Unexpected{paths.error()};
    std::vector<Document> files;
    for (const auto& path : *paths) {
        try {
            auto file = read_document(path);
            if (file)
                files.push_back(std::move(*file));
            else if (!skip)
                return Unexpected{file.error()};
        } catch (const std::exception& ex) {
            if (!skip) return failure(Error::Io, ex.what());
        }
    }
    return files;
}
Json stamped(const EditableDomainDef& item) {
    auto result = authoring::editable_json(item);
    result["updatedAt"] = authoring::timestamp();
    return result;
}
void write_file(const std::string& path, const Json& value) {
    lapilli::fs::write_file(from_utf8(path), lapilli::json::stringify(value, 2) + "\n");
}
AuthoringResult<EditableDomainDef> checked(const EditableDomainDef& input) {
    auto item = with_valid_regex_rules(input);
    if (!item) return Unexpected{item.error()};
    const auto status = assert_domain_definition_name(item->definition->name);
    if (!status) return failure(Error::InvalidName, status.error().message);
    return item;
}
} // namespace

std::string domains_dir(std::string_view root) {
    return project::path::join(root, kCommittedOntologyDirRel);
}
AuthoringResult<std::string> domain_file_name(std::string_view name) {
    try {
        const auto trimmed = lapilli::text::js_trim(name);
        const auto lower = js::to_lower(trimmed);
        if (!lower) return failure(Error::InvalidInput, std::string{js::to_string(lower.error())});
        std::string slug;
        bool separator = false;
        for (const auto ch : *lower) {
            if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) {
                if (separator) slug += '-';
                slug += ch;
                separator = false;
            } else
                separator = !slug.empty();
        }
        if (slug.empty()) slug = "domain";
        return slug + "." + lapilli::crypto::sha256_hex(trimmed).substr(0, 8) + ".json";
    } catch (const std::exception& ex) {
        return failure(Error::Digest, ex.what());
    }
}
AuthoringResult<EditableDomainDef> draft_to_editable_def(const DomainDraft& draft) {
    const auto status = assert_domain_definition_name(draft.name);
    if (!status) return failure(Error::InvalidName, status.error().message);
    auto def = std::make_shared<DomainDef>();
    def->name = draft.name;
    def->description = draft.description;
    const auto add = [&](const Names& patterns, std::string_view by) {
        for (const auto& pattern : patterns)
            def->preset_rules.push_back(
                {"couplingCap",
                 {{"targetPattern", pattern}, {"by", by}, {"maxFanOut", 9007199254740991LL}}});
    };
    add(draft.path_patterns, "path");
    add(draft.name_patterns, "name");
    def->card_template = "Summarise the \"" + draft.name + "\" domain: " + draft.description;
    EditableDomainDef result{
        def, DomainSource::SpecDraft, {}, draft.mechanics, draft.spec_refs, draft.rationale, {}};
    // Fields added by a later approval follow the ones the draft already had.
    def->source_definition = authoring::editable_json(result);
    return result;
}

AuthoringResult<Names> editable_domain_document_paths(std::string_view dir) noexcept {
    try {
        const auto path = from_utf8(dir);
        std::error_code ec;
        const fs::directory_iterator files{path, ec};
        if (ec == std::errc::no_such_file_or_directory) return Names{};
        if (ec) return failure(Error::Io, ec.message());
        Names paths;
        for (const auto& item : files) {
            const auto name = lapilli::text::ascii_lower(to_utf8(item.path().filename()));
            if (!fs::is_regular_file(item.symlink_status()) || name == kBuiltinSelectionFile ||
                lapilli::text::ascii_lower(to_utf8(item.path().extension())) != ".json")
                continue;
            paths.push_back(project::path::join(dir, to_utf8(item.path().filename())));
        }
        std::ranges::sort(paths, lapilli::text::JsLess{});
        return paths;
    } catch (const std::exception& ex) {
        return failure(Error::Io, ex.what());
    }
}
AuthoringResult<Docs> load_editable_domains(std::string_view dir,
                                            LoadEditableDomainsOptions options) noexcept {
    try {
        auto files = load_documents(dir, options.skip_invalid);
        if (!files) return Unexpected{files.error()};
        Docs result;
        for (auto& file : *files)
            for (auto& item : file.rows) result.push_back(std::move(item));
        return result;
    } catch (const std::exception& ex) {
        return failure(Error::Io, ex.what());
    }
}
AuthoringResult<EditableDomainDef> with_valid_regex_rules(const EditableDomainDef& input) {
    if (!input.definition) return failure(Error::InvalidInput, "missing definition");
    auto row = authoring::editable_json(input);
    auto kept = Json::array();
    for (const auto& rule : row.at("presetRules")) {
        const auto invalid =
            invalid_regex_params(rule.contains("params") ? &rule.at("params") : nullptr);
        for (const auto& error : invalid)
            std::cerr << "[anatomia/domains] " << input.definition->name << ": " << error.key
                      << "=\"" << error.pattern << "\" を落としました (" << error.problem << ")\n";
        if (invalid.empty()) kept.push_back(rule);
    }
    if (kept.size() == row.at("presetRules").size()) return input;
    row["presetRules"] = std::move(kept);
    return authoring::decode_document(row);
}
AuthoringResult<std::string> save_editable_domain(std::string_view dir,
                                                  const EditableDomainDef& input) noexcept {
    try {
        const auto item = checked(input);
        if (!item) return Unexpected{item.error()};
        fs::create_directories(from_utf8(dir));
        const auto name = domain_file_name(item->definition->name);
        if (!name) return Unexpected{name.error()};
        auto path = project::path::join(dir, *name);
        write_file(path, stamped(*item));
        return path;
    } catch (const std::exception& ex) {
        return failure(Error::Io, ex.what());
    }
}
AuthoringResult<Names> save_editable_domains(std::string_view dir,
                                             std::span<const EditableDomainDef> items) noexcept {
    try {
        std::map<std::string, EditableDomainDef> replacements;
        for (const auto& input : items) {
            auto item = checked(input);
            if (!item) return Unexpected{item.error()};
            const auto& name = input.definition->name;
            if (!replacements.emplace(name, std::move(*item)).second)
                return failure(Error::DuplicateDefinition,
                               "duplicate domain definition \"" + name + "\"");
        }
        auto files = load_documents(dir, false);
        if (!files) return Unexpected{files.error()};
        std::set<std::string> handled;
        Names paths;
        for (auto& file : *files) {
            bool changed = false;
            for (auto& row : file.rows) {
                const auto it = replacements.find(row.definition->name);
                if (it == replacements.end()) continue;
                row = it->second;
                handled.insert(it->first);
                changed = true;
            }
            if (!changed) continue;
            auto payload = Json::array();
            for (const auto& row : file.rows) payload.push_back(stamped(row));
            write_file(file.path, file.array ? payload : payload.front());
            paths.push_back(file.path);
        }
        for (const auto& item : items)
            if (!handled.contains(item.definition->name)) {
                auto path = save_editable_domain(dir, item);
                if (!path) return Unexpected{path.error()};
                paths.push_back(std::move(*path));
            }
        return paths;
    } catch (const std::exception& ex) {
        return failure(Error::Io, ex.what());
    }
}
AuthoringResult<DomainDef> to_domain_def(const EditableDomainDef& def) {
    if (!def.definition) return failure(Error::InvalidInput, "missing definition");
    const auto valid = assert_domain_definition_name(def.definition->name);
    if (!valid) return failure(Error::InvalidName, valid.error().message);
    auto result = *def.definition;
    const auto row = authoring::definition_json(result);
    auto raw = Json::object();
    for (const auto key : {"name", "description", "role", "presetRules", "templateRules",
                           "cardTemplate", "membership"})
        if (row.contains(key)) raw[key] = row.at(key);
    result.source_definition = std::move(raw);
    return result;
}
} // namespace anatomia::domains
