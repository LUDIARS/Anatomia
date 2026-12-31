#include "dag/parser.hpp"

#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>
#include <lapilli/text.hpp>

#include <concepts>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace anatomia::dag {
namespace {
namespace fs = std::filesystem;

static_assert(std::same_as<decltype(parse(u"", Lang::Cpp)), Expected<Tree, DagDiagnostic>>);
static_assert(noexcept(parse(u"", Lang::Cpp)));
static_assert(std::same_as<decltype(std::declval<const Tree&>().root_node()), const AstNode&>);
static_assert(
    std::same_as<decltype(std::declval<const Tree&>().node_info(std::declval<const AstNode&>())),
                 const Tree::NodeInfo*>);

std::string read_file(const fs::path& path) {
    std::ifstream input{path, std::ios::binary};
    LAPILLI_CHECK(input.is_open());
    const std::string contents{std::istreambuf_iterator<char>{input},
                               std::istreambuf_iterator<char>{}};
    LAPILLI_CHECK(!input.bad());
    return contents;
}

Lang fixture_lang(const fs::path& file) {
    const auto ext = file.extension();
    if (ext == ".cs") return Lang::CSharp;
    if (ext == ".tsx" || ext == ".jsx") return Lang::Tsx;
    if (ext == ".ts" || ext == ".mts" || ext == ".cts" || ext == ".js" || ext == ".mjs" ||
        ext == ".cjs")
        return Lang::TypeScript;
    return Lang::Cpp;
}

// Rebuild named and field indexes from the positional sequence and compare pointer identity.
void check_links(const Tree& tree, const AstNode& parent) {
    AstNode::Children named;
    decltype(parent.fields) fields;
    const AstNode* previous = nullptr;
    for (const auto* child : parent.children) {
        LAPILLI_CHECK(child != nullptr);
        LAPILLI_CHECK_EQ(child->parent, &parent);
        const auto* info = tree.node_info(*child);
        LAPILLI_CHECK(info != nullptr);
        LAPILLI_CHECK_EQ(info->previous_sibling, previous);
        LAPILLI_CHECK_EQ(info->previous_named_sibling, named.empty() ? nullptr : named.back());
        previous = child;
        if (child->is_named) named.push_back(child);
        if (info->field_name) {
            const auto& name = *info->field_name;
            if (!fields.has(name)) fields.set(name, {});
            fields.get(name)->push_back(child);
        }
    }
    LAPILLI_CHECK_EQ(parent.named_children, named);
    LAPILLI_CHECK_EQ(parent.fields, fields);
    const AstNode* next = nullptr;
    for (auto it = parent.children.rbegin(); it != parent.children.rend(); ++it) {
        LAPILLI_CHECK_EQ(tree.node_info(**it)->next_named_sibling, next);
        if ((*it)->is_named) next = *it;
    }
}

// Serialize every node independently from the Node-generated expected rows.
std::string ast_rows(const Tree& tree, std::u16string_view source) {
    std::ostringstream rows;
    const auto& root = tree.root_node();
    LAPILLI_CHECK(root.parent == nullptr);
    std::vector<std::pair<const AstNode*, std::size_t>> pending{{&root, 0}};
    while (!pending.empty()) {
        const auto [node, depth] = pending.back();
        pending.pop_back();
        const auto* info = tree.node_info(*node);
        LAPILLI_CHECK(info != nullptr);
        LAPILLI_CHECK(node->start_index <= info->end_index && info->end_index <= source.size());
        LAPILLI_CHECK_EQ(node->text, lapilli::text::to_utf8(source.substr(
                                         node->start_index, info->end_index - node->start_index)));
        check_links(tree, *node);
        rows << depth << '\t' << node->type << '\t' << info->field_name.value_or("-") << '\t'
             << node->is_named << '\t' << node->is_extra << '\t' << info->is_missing << '\t'
             << node->start_index << '\t' << info->end_index << '\t' << node->start_position.row
             << ':' << node->start_position.column << '\t' << node->end_position.row << ':'
             << node->end_position.column << '\n';
        for (auto it = node->children.rbegin(); it != node->children.rend(); ++it) {
            pending.emplace_back(*it, depth + 1);
        }
    }
    return rows.str();
}

// Discover both inventories so no missing source or extra TSV disappears from the comparison.
std::set<fs::path> fixture_sources(const fs::path& fixtures) {
    std::set<fs::path> inputs;
    for (const auto& entry : fs::recursive_directory_iterator{fixtures}) {
        if (!entry.is_regular_file() || entry.path().extension() != ".fixture") continue;
        auto file = entry.path().lexically_relative(fixtures);
        if (file.parent_path().filename() == "src") inputs.insert(file.replace_extension());
    }
    return inputs;
}

std::set<fs::path> golden_sources(const fs::path& golden) {
    std::set<fs::path> outputs;
    for (const auto& entry : fs::recursive_directory_iterator{golden}) {
        if (entry.path().extension() != ".tsv") continue;
        auto file = entry.path().lexically_relative(golden);
        outputs.insert(file.replace_extension());
    }
    return outputs;
}

constexpr auto kGoldenComparison =
    "all market and recovery ASTs match Node, including every unnamed child";
// Keep both the ordinary corpus and all error-recovery grammars in the comparison.
LAPILLI_TEST(kGoldenComparison) {
    const fs::path fixtures{"fixtures"};
    const fs::path golden{"golden/ast"};
    const auto inputs = fixture_sources(fixtures);
    const auto outputs = golden_sources(golden);
    LAPILLI_CHECK_EQ(inputs, outputs);
    std::size_t market = 0;
    std::size_t recovery = 0;
    for (const auto& file : inputs) {
        if (*file.begin() == "market") ++market;
        if (*file.begin() == "recovery") ++recovery;
        auto source_path = fixtures / file;
        source_path += ".fixture";
        const auto source = lapilli::text::to_utf16(read_file(source_path));
        const auto tree = parse(source, fixture_lang(file));
        LAPILLI_CHECK(tree.has_value());
        const auto actual = ast_rows(*tree, source);
        auto golden_path = golden / file;
        golden_path += ".tsv";
        const auto expected = read_file(golden_path);
        if (actual != expected) {
            throw lapilli::test::Failure("AST mismatch in " + file.generic_string() +
                                         "\nexpected:\n" + expected + "\nactual:\n" + actual);
        }
    }
    LAPILLI_CHECK(market >= 18U);
    LAPILLI_CHECK(recovery >= 20U);
}

constexpr auto kTreeLifetime =
    "tree copies retain text and addresses after the input and original tree expire";
LAPILLI_TEST(kTreeLifetime) {
    const auto copy = [] {
        const std::u16string source = u"const value = '🧭';\r\n";
        const auto parsed = parse(source, Lang::TypeScript);
        LAPILLI_CHECK(parsed.has_value());
        return std::pair{*parsed, &parsed->root_node()};
    }();
    const auto& [tree, original] = copy;
    LAPILLI_CHECK_EQ(&tree.root_node(), original);
    LAPILLI_CHECK_EQ(original->text, "const value = '🧭';\r\n");
    LAPILLI_CHECK_EQ(tree.node_info(*original)->end_index, 21U);
    const auto other = parse(u"const value = '🧭';\r\n", Lang::TypeScript);
    LAPILLI_CHECK(other.has_value());
    LAPILLI_CHECK(tree.node_info(other->root_node()) == nullptr);
    LAPILLI_CHECK(tree.node_info(AstNode{}) == nullptr);
}

constexpr auto kScannerReset =
    "explicit length preserves embedded NUL and reset of the C++ raw-string scanner";
LAPILLI_TEST(kScannerReset) {
    using namespace std::string_view_literals;
    const auto source = u"auto text = R\"x(a)x\";\0int n;\n"sv;
    const auto tree = parse(source, Lang::Cpp);
    LAPILLI_CHECK(tree.has_value());
    LAPILLI_CHECK_EQ(tree->root_node().text, lapilli::text::to_utf8(source));
    LAPILLI_CHECK_EQ(tree->node_info(tree->root_node())->end_index, source.size());
    LAPILLI_CHECK(!tree->root_node().descendants_of_type("raw_string_literal").empty());
}

constexpr auto kDepthLimit =
    "each grammar accepts the same deepest nesting as Node and refuses one more level";
LAPILLI_TEST(kDepthLimit) {
    const auto depth = lapilli::json::parse(read_file("golden/04/main-sync.json")).at("depth");
    LAPILLI_CHECK_EQ(depth.at("max").get<std::size_t>(), kMaxSyntaxDepth);
    const auto& limits = depth.at("limits");
    LAPILLI_CHECK_EQ(limits.size(), 4U);
    for (std::size_t i = 0; i < limits.size(); ++i) {
        const auto& shape = limits.at(i).at("shape");
        const auto part = [&shape](std::size_t at) { return shape.at(at).get<std::string>(); };
        const auto nested = [&part](std::size_t count) {
            auto source = part(0);
            for (std::size_t level = 0; level < count; ++level) source += part(1);
            source += part(2);
            for (std::size_t level = 0; level < count; ++level) source += part(3);
            return lapilli::text::to_utf16(source + part(4));
        };
        const auto lang = static_cast<Lang>(i);
        const auto accepted = limits.at(i).at("accepted").get<std::size_t>();
        LAPILLI_CHECK(parse(nested(accepted), lang).has_value());
        const auto refused = parse(nested(accepted + 1), lang);
        LAPILLI_CHECK(!refused);
        LAPILLI_CHECK_EQ(refused.error().code, DagError::SyntaxTooDeep);
        LAPILLI_CHECK_EQ(to_string(refused.error().code), "SyntaxTooDeep");
        LAPILLI_CHECK_EQ(refused.error().message, limits.at(i).at("message").get<std::string>());
    }
}

constexpr auto kInvalidLanguage =
    "an invalid grammar selection is a diagnostic, distinct from syntax recovery";
LAPILLI_TEST(kInvalidLanguage) {
    const auto invalid = parse(u"", static_cast<Lang>(-1));
    LAPILLI_CHECK(!invalid);
    LAPILLI_CHECK_EQ(invalid.error().code, DagError::ParserFailure);
    LAPILLI_CHECK_EQ(to_string(invalid.error().code), "ParserFailure");
    LAPILLI_CHECK_EQ(invalid.error().message, "tree-sitter failed to parse unknown source");
}

} // namespace
} // namespace anatomia::dag
