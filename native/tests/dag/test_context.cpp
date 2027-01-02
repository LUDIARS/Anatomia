#include "common/environment.hpp"
#include "dag_cases.hpp"

#include <lapilli/json.hpp>

#include <iostream>
#include <variant>

namespace anatomia::dag {
namespace {
using lapilli::json::parse;
using lapilli::json::stringify;

void check(const Json& expected, const std::string& key, const Json& value) {
    LAPILLI_CHECK(expected.contains(key));
    if (expected.at(key) != value) cases::equal(key, stringify(value), stringify(expected.at(key)));
}

void optional(const Json& expected, const std::string& key,
              const std::optional<std::string>& value) {
    LAPILLI_CHECK_EQ(expected.contains(key), value.has_value());
    if (value) check(expected, key, *value);
}

void nullable(const Json& expected, const std::string& key,
              const OptionalNullable<std::string>& value) {
    if (std::holds_alternative<std::monostate>(value)) {
        LAPILLI_CHECK(!expected.contains(key));
    } else if (const auto* text = std::get_if<std::string>(&value)) {
        check(expected, key, *text);
    } else {
        check(expected, key, nullptr);
    }
}

void range(const Json& expected, const SourceRange& actual) {
    const auto& source = expected.at("sourceRange");
    check(source.at("start"), "line", actual.start.line);
    check(source.at("start"), "column", actual.start.column);
    check(source.at("end"), "line", actual.end.line);
    check(source.at("end"), "column", actual.end.column);
    check(source, "filePath", actual.file_path);
}

void check_function(const Json& expected, const FunctionNode& fn) {
    check(expected, "name", fn.name);
    check(expected, "signature", fn.signature);
    check(expected, "lexicalContext", fn.lexical_context.value());
    optional(expected, "enclosingType", fn.enclosing_type);
    nullable(expected, "returnType", fn.return_type);
    nullable(expected, "returnElementType", fn.return_element_type);
    LAPILLI_CHECK_EQ(expected.contains("accessor"), fn.accessor.has_value());
    if (fn.accessor)
        check(expected, "accessor", *fn.accessor == FunctionNode::Accessor::Get ? "get" : "set");
    LAPILLI_CHECK_EQ(expected.contains("params"), fn.params.has_value());
    if (fn.params) {
        const auto& params = expected.at("params");
        LAPILLI_CHECK_EQ(params.size(), fn.params->size());
        for (std::size_t i = 0; i < params.size(); ++i) {
            const auto& param = fn.params->at(i);
            check(params.at(i), "name", param.name);
            if (param.type)
                check(params.at(i), "type", *param.type);
            else
                check(params.at(i), "type", nullptr);
            nullable(params.at(i), "elementType", param.element_type);
        }
    }
    range(expected, fn.source_range);
    check(expected, "signatureShape", fn.signature_shape.value());
    if (expected.contains("normalized")) check(expected, "normalized", normalize(*fn.body_ast));
    check(expected, "structuralHash", fn.structural_hash.value());
    check(expected, "id", fn.id.value().value);
}

void check_type(const Json& expected, const TypeDecl& type) {
    check(expected, "name", type.name);
    check(expected, "bases", type.bases);
    check(expected, "filePath", type.file_path);
    range(expected, type.source_range.value());
    LAPILLI_CHECK_EQ(expected.contains("fields"), type.fields.has_value());
    if (!type.fields) return;
    const auto& fields = expected.at("fields");
    LAPILLI_CHECK_EQ(fields.size(), type.fields->size());
    for (std::size_t i = 0; i < fields.size(); ++i) {
        const auto& field = type.fields->at(i);
        check(fields.at(i), "name", field.name);
        if (field.type)
            check(fields.at(i), "type", *field.type);
        else
            check(fields.at(i), "type", nullptr);
        nullable(fields.at(i), "elementType", field.element_type);
        optional(fields.at(i), "initCall", field.init_call);
    }
}

std::size_t compare_file(const Json& expected, const std::string& path, const std::string& source) {
    try {
        const auto file = cases::analyze(path, source, expected.at("path").get<std::string>());
        const auto& functions = expected.at("functions");
        LAPILLI_CHECK_EQ(functions.size(), file.functions.size());
        for (std::size_t i = 0; i < functions.size(); ++i)
            check_function(functions.at(i), file.functions[i]);
        LAPILLI_CHECK_EQ(expected.contains("types"), file.types.has_value());
        if (file.types) {
            const auto& types = expected.at("types");
            LAPILLI_CHECK_EQ(types.size(), file.types->size());
            for (std::size_t i = 0; i < types.size(); ++i)
                check_type(types.at(i), file.types->at(i));
        }
        check(expected, "hash", file.hash.value());
        return functions.size();
    } catch (const std::exception& error) {
        throw lapilli::test::Failure(path + ": " + error.what());
    }
}

constexpr auto kContexts = "all functions and types in Node market and recovery contexts";
LAPILLI_TEST(kContexts) {
    for (const std::string name : {"market", "recovery"}) {
        const auto context = parse(cases::read("golden/context/" + name + ".json"));
        const auto prefix = context.at("repoPath").get<std::string>() + "/";
        const auto& files = context.at("files");
        std::size_t count = 0;
        for (const auto& file : files) {
            const auto full = file.at("path").get<std::string>();
            LAPILLI_CHECK(full.starts_with(prefix));
            const auto path = full.substr(prefix.size());
            count +=
                compare_file(file, path, cases::read("fixtures/" + name + "/" + path + ".fixture"));
        }
        LAPILLI_CHECK(files.size() >= (name == "market" ? 18U : 20U));
        LAPILLI_CHECK(count >= (name == "market" ? 16U : 14U));
    }

    // check_self.mjs supplies additional live Node records. The committed contexts
    // above always run, including under CTest without Node or a checkout of src/.
    if (const auto live = anatomia::read_environment_variable("ANATOMIA_DAG_TEST_INPUT")) {
        std::ifstream input{*live, std::ios::binary};
        LAPILLI_CHECK(input.is_open());
        std::size_t files = 0;
        std::size_t functions = 0;
        for (std::string line; std::getline(input, line);) {
            const auto item = parse(line);
            functions += compare_file(item.at("file"), item.at("path"), item.at("source"));
            ++files;
        }
        LAPILLI_CHECK(input.eof() && !input.bad() && files > 0);
        std::cout << "checked " << files << " files, " << functions << " functions\n";
    }
}
} // namespace
} // namespace anatomia::dag
