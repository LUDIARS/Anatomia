#include "typescript.hpp"
#include "parse_tree.hpp"
#include <algorithm>
#include <map>
#include <set>

extern "C" const TSLanguage* tree_sitter_typescript();
#ifdef ANATOMIA_TSX
extern "C" const TSLanguage* tree_sitter_tsx();
#endif

namespace anatomia::dag {
namespace {
std::string_view kind(TSNode n) {
    return ts_node_is_null(n) ? "" : ts_node_type(n);
}

TSNode field(TSNode n, std::string_view key) {
    return ts_node_child_by_field_name(n, key.data(), key.size());
}

bool skipped(TSNode n) {
    return ts_node_is_extra(n) || kind(n) == "comment";
}

std::string text(TSNode node, std::string_view source) {
    const auto start = ts_node_start_byte(node);
    return std::string(source.substr(start, ts_node_end_byte(node) - start));
}

// Fail closed on wrappers that could contain an unvisited definition.
template<class Visit>
void children(TSNode n, Visit visit) {
    const auto count = ts_node_named_child_count(n);
    for (uint32_t i = 0; i < count; ++i) {
        auto child = ts_node_named_child(n, i);
        if (!skipped(child)) visit(child);
    }
}

// The node starts on a token. Drop trailing ECMAScript trim whitespace
// from the signature prefix while preserving comments and internal spacing.
std::string signature_prefix(std::string_view bytes) {
    std::size_t end = 0;
    for (std::size_t i = 0; i < bytes.size();) {
        unsigned long cp{};
        const auto* data = reinterpret_cast<const unsigned char*>(bytes.data() + i);
        int n = UTF8_getc(data, static_cast<int>(bytes.size() - i), &cp);
        if (n <= 0) throw SourceError::encoding;
        i += n;
        if ((cp >= 9 && cp <= 13) || cp == 32 || cp == 0xa0 || cp == 0x1680 ||
            (cp >= 0x2000 && cp <= 0x200a) || cp == 0x2028 || cp == 0x2029 ||
            cp == 0x202f || cp == 0x205f || cp == 0x3000 || cp == 0xfeff) continue;
        end = i;
    }
    return std::string(bytes.substr(0, end));
}

struct Definitions : TypeScriptFile {
    uint32_t previous = 0;

    void add(SourceAnchor anchor, TSNode fn, TSNode body, std::string_view source) {
        // Definitions are visited in order. Scan each line prefix only once.
        const auto point = ts_node_start_point(fn);
        const auto start = ts_node_start_byte(fn);
        uint32_t column = 0;
        auto from = start - point.column;
        if (!items.empty() && items.back().anchor.start_line == point.row) {
            column = items.back().start_column;
            from = previous;
        }
        for (unsigned char c : source.substr(from, start - from)) {
            if ((c & 0xc0) != 0x80) column += c >= 0xf0 ? 2 : 1;
        }
        previous = start;
        auto prefix = source.substr(start, ts_node_start_byte(body) - start);
        items.push_back({std::move(anchor), column, signature_prefix(prefix)});
    }
};

bool type_node(std::string_view type) {
    static const std::set<std::string_view> kinds{
        "type_parameters", "type_parameter", "constraint", "default_type",
        "type_identifier", "generic_type", "type_arguments", "nested_type_identifier",
        "array_type", "predefined_type", "type_annotation"};
    return kinds.contains(type);
}

// Opt in only plain, distinct names with optional extends clauses. A false
// result preserves the old simple-type path, including its existing defaults.
bool compound_constraints(TSNode list, std::string_view source) {
    std::set<std::string> names;
    bool allowed = true;
    children(list, [&](TSNode param) {
        const auto name = field(param, "name");
        const auto bound = field(param, "constraint");
        if (kind(param) != "type_parameter" || kind(name) != "type_identifier" ||
            !names.insert(text(name, source)).second) allowed = false;
        // The pinned grammar accepts both ':' and 'extends' as constraint
        // tokens, and 'const' is unnamed. Inspect concrete children too.
        if (!ts_node_is_null(bound) && kind(ts_node_child(bound, 0)) != "extends")
            allowed = false;
        for (uint32_t i = 0; i < ts_node_child_count(param); ++i) {
            const auto part = ts_node_child(param, i);
            if (!skipped(part) && !ts_node_eq(part, name) && !ts_node_eq(part, bound))
                allowed = false;
        }
    });
    return allowed;
}

bool checked_compound(TSNode node, bool allowed) {
    const auto type = kind(node);
    const bool binary = type == "union_type" || type == "intersection_type";
    if (!binary && type != "parenthesized_type") return false;
    if (!allowed) throw SourceError::unsupported;
    // Ignore comments but reject unary nodes such as the right side of A | | B.
    unsigned operands = 0;
    children(node, [&](TSNode) { ++operands; });
    if (operands != (binary ? 2u : 1u)) throw SourceError::unsupported;
    return true;
}

// Class metadata is not rendered into signatures. Validate these subtrees
// separately so a computed base or unsupported constraint cannot disappear.
void validate_type(TSNode node, bool compound = false, unsigned depth = 1) {
    if (depth > 128) throw SourceError::depth;
    if (!type_node(kind(node)) && !checked_compound(node, compound) &&
        !(kind(node) == "identifier" && kind(ts_node_parent(node)) == "nested_type_identifier"))
        throw SourceError::unsupported;
    children(node, [&](TSNode child) { validate_type(child, compound, depth + 1); });
}

void unique_push(std::vector<std::string>& values, const std::string& value) {
    if (std::ranges::find(values, value) == values.end()) values.push_back(value);
}

// Validate the entire path before rendering. A call, subscript or optional
// link anywhere in the chain is not an identifier-rooted dotted name.
void validate_dotted_name(TSNode part, unsigned max_links) {
    for (unsigned depth = 0; kind(part) == "member_expression"; ++depth) {
        if (depth >= max_links) throw SourceError::depth;
        if (kind(field(part, "property")) != "property_identifier" ||
            !ts_node_is_null(field(part, "optional_chain"))) throw SourceError::unsupported;
        part = field(part, "object");
    }
    if (kind(part) != "identifier") throw SourceError::unsupported;
}

std::string base_name(TSNode base, std::string_view source) {
    if (kind(base) == "identifier") return text(base, source);
    if (kind(base) == "member_expression") {
        validate_dotted_name(base, 128);
        return text(field(base, "property"), source);
    }
    validate_type(base);
    if (kind(base) == "generic_type") base = field(base, "name");
    if (kind(base) == "nested_type_identifier") base = field(base, "name");
    if (kind(base) != "type_identifier") throw SourceError::unsupported;
    return text(base, source);
}

std::vector<std::string> script_bases(TSNode heritage, std::string_view source) {
    std::vector<std::string> result;
    children(heritage, [&](TSNode clause) {
        if (kind(clause) != "extends_clause" && kind(clause) != "implements_clause")
            throw SourceError::unsupported;
        unsigned names = 0;
        children(clause, [&](TSNode child) {
            if (kind(child) == "type_arguments") validate_type(child);
            else {
                ++names;
                unique_push(result, base_name(child, source));
            }
        });
        if (!names || (kind(clause) == "extends_clause" && names != 1))
            throw SourceError::unsupported;
    });
    return result;
}

// The TSX grammar also accepts mismatched tag names. Check pairs before
// normalization drops property names and JSX text, including inside arrows.
void validate_jsx(TSNode n, std::string_view source) {
    const auto type = kind(n);
    if (type == "jsx_element") {
        auto open = field(n, "open_tag"), close = field(n, "close_tag");
        if (kind(open) != "jsx_opening_element" || kind(close) != "jsx_closing_element")
            throw SourceError::unsupported;
        auto a = field(open, "name"), b = field(close, "name");
        if (ts_node_is_null(a) != ts_node_is_null(b) ||
            (!ts_node_is_null(a) && text(a, source) != text(b, source)))
            throw SourceError::syntax;
    } else if (type == "jsx_opening_element" || type == "jsx_self_closing_element") {
        if (!ts_node_is_null(field(n, "type_arguments"))) throw SourceError::unsupported;
    }
}

// Tree-sitter can put a lexical or function declaration directly after
// if (...) or else. Require a block for declarations and inspect both arms,
// including branches that would be unreachable at run time.
void validate_if(TSNode node) {
    const auto arm = [](TSNode statement) {
        const auto type = kind(statement);
        if (type != "statement_block" && type != "return_statement" &&
            type != "expression_statement" && type != "if_statement" && type != "throw_statement" &&
            type != "continue_statement")
            throw SourceError::unsupported;
    };
    if (kind(field(node, "condition")) != "parenthesized_expression")
        throw SourceError::unsupported;
    arm(field(node, "consequence"));
    const auto alternative = field(node, "alternative");
    if (ts_node_is_null(alternative)) return;
    if (kind(alternative) != "else_clause") throw SourceError::unsupported;
    unsigned count = 0;
    children(alternative, [&](TSNode child) {
        arm(child);
        ++count;
    });
    if (count != 1) throw SourceError::unsupported;
}

// Only value expressions inside function bodies. In particular, rendering
// a top-level callback registration also walks its surrounding arguments.
bool body_value(TSNode node) {
    static const std::set<std::string_view> positions{
        "return_statement", "throw_statement", "binary_expression", "arguments", "array",
        "variable_declarator", "assignment_expression", "parenthesized_expression",
        "unary_expression", "member_expression", "arrow_function"};
    const auto container = ts_node_parent(node);
    // A container alone does not imply a value. Distinguish the key, index,
    // and branch slots before applying the common function-body boundary.
    const auto slot = [&](std::string_view name) { return ts_node_eq(field(container, name), node); };
    if (kind(container) == "pair") {
        if (!slot("value")) return false;
    } else if (kind(container) == "ternary_expression") {
        if (!slot("consequence") && !slot("alternative")) return false;
    } else if (kind(container) == "subscript_expression") {
        if (!slot("index")) return false;
    } else if (!positions.contains(kind(container))) return false;
    for (auto parent = ts_node_parent(node); !ts_node_is_null(parent);
         node = parent, parent = ts_node_parent(node)) {
        const auto type = kind(parent);
        if (type == "jsx_expression" || type == "formal_parameters") return false;
        if (type == "function_declaration" || type == "method_definition" ||
            type == "function_expression" || type == "arrow_function")
            return ts_node_eq(field(parent, "body"), node);
    }
    return false;
}

// Validate the expression shape before the existing renderer walks every
// child. No branch selection, property lookup, or name resolution is done.
void validate_value_expression(TSNode node) {
    if (!body_value(node)) throw SourceError::unsupported;
    const auto type = kind(node);
    if (type == "undefined") {
        const auto parent = ts_node_parent(node);
        const auto op = kind(field(parent, "operator"));
        if (kind(parent) != "binary_expression" || (op != "===" && op != "!=="))
            throw SourceError::unsupported;
        return;
    }

    for (auto child = node, parent = ts_node_parent(child); !ts_node_is_null(parent);
         child = parent, parent = ts_node_parent(parent)) {
        if (kind(parent) == "assignment_expression" && ts_node_eq(field(parent, "left"), child))
            throw SourceError::unsupported;
        if (kind(parent) == type) throw SourceError::unsupported;
    }
    if (type == "subscript_expression") {
        static const std::set<std::string_view> receivers{
            "identifier", "member_expression", "call_expression"};
        static const std::set<std::string_view> indices{
            "identifier", "number", "string", "binary_expression"};
        if (!receivers.contains(kind(field(node, "object"))) ||
            !indices.contains(kind(field(node, "index"))) ||
            !ts_node_is_null(field(node, "optional_chain"))) throw SourceError::unsupported;
        return;
    }
    static const std::set<std::string_view> conditions{
        "identifier", "binary_expression", "member_expression", "call_expression"};
    static const std::set<std::string_view> branches{
        "identifier", "call_expression", "array", "string", "template_string",
        "null", "number", "true", "false"};
    if (type != "ternary_expression" || !conditions.contains(kind(field(node, "condition"))) ||
        !branches.contains(kind(field(node, "consequence"))) ||
        !branches.contains(kind(field(node, "alternative")))) throw SourceError::unsupported;
}

// Keep object literals separate from binding patterns and type declarations.
// Only the four observed value positions are supported. Do not admit nested
// objects through a call or another wrapper inside a property value.
void validate_object(TSNode node) {
    const auto position = kind(ts_node_parent(node));
    if ((position != "return_statement" && position != "arguments" &&
         position != "variable_declarator" && position != "assignment_expression") ||
        !body_value(node)) throw SourceError::unsupported;
    for (auto parent = ts_node_parent(node); !ts_node_is_null(parent); parent = ts_node_parent(parent))
        if (kind(parent) == "object") throw SourceError::unsupported;

    static const std::set<std::string_view> values{
        "identifier", "member_expression", "call_expression", "binary_expression",
        "array", "string", "null", "number", "true", "false", "ternary_expression"};
    // The pinned grammar accepts holes even in objects. Check separators
    // explicitly, preserving empty objects, comments and one trailing comma.
    const auto count = ts_node_child_count(node);
    if (count < 2 || kind(ts_node_child(node, 0)) != "{" ||
        kind(ts_node_child(node, count - 1)) != "}") throw SourceError::unsupported;
    bool expect_item = true;
    for (uint32_t i = 1; i < count - 1; ++i) {
        const auto item = ts_node_child(node, i);
        if (skipped(item)) continue;
        if (!expect_item) {
            if (kind(item) != ",") throw SourceError::unsupported;
            expect_item = true;
            continue;
        }
        expect_item = false;
        if (kind(item) == "shorthand_property_identifier") continue;
        if (kind(item) != "pair" || kind(field(item, "key")) != "property_identifier" ||
            !values.contains(kind(field(item, "value"))))
            throw SourceError::unsupported;
    }
}

// Use only the pinned grammar's tokens. Never compile or match the pattern.
// Node drops both leaf spellings but retains the presence of a flags node.
void validate_regex(TSNode node, std::string_view source) {
    const auto parent = ts_node_parent(node);
    const auto count = ts_node_child_count(node);
    if ((kind(parent) != "arguments" &&
         !(kind(parent) == "member_expression" && ts_node_eq(field(parent, "object"), node))) ||
        !body_value(node) || (count != 3 && count != 4) ||
        kind(ts_node_child(node, 0)) != "/" || kind(ts_node_child(node, 1)) != "regex_pattern" ||
        kind(ts_node_child(node, 2)) != "/")
        throw SourceError::unsupported;
    // The grammar can absorb a bare CR or Unicode line separator into
    // regex_pattern. No ECMAScript line terminator belongs in the token.
    const auto pattern = text(ts_node_child(node, 1), source);
    if (pattern.find_first_of("\r\n") != pattern.npos ||
        pattern.contains("\u2028") || pattern.contains("\u2029"))
        throw SourceError::syntax;
    if (count == 4) {
        const auto flags = ts_node_child(node, 3);
        const auto value = text(flags, source);
        if (kind(flags) != "regex_flags" || (value != "g" && value != "i"))
            throw SourceError::unsupported;
    }
}

TSNode only_operand(TSNode node) {
    TSNode operand{};
    children(node, [&](TSNode child) {
        if (!ts_node_is_null(operand)) throw SourceError::unsupported;
        operand = child;
    });
    if (ts_node_is_null(operand)) throw SourceError::unsupported;
    return operand;
}

// checked_compound already requires two operands. Accept the literal only
// on the right of a direct signature union, never via a nested type argument,
// constraint, binding default or body annotation.
void validate_signature_literal(TSNode literal) {
    const auto sum = ts_node_parent(literal);
    if (kind(sum) != "union_type") throw SourceError::unsupported;
    const auto annotation = ts_node_parent(sum);
    if (kind(annotation) != "type_annotation") throw SourceError::unsupported;
    const auto owner = ts_node_parent(annotation);
    const bool parameter = kind(owner) == "required_parameter";
    if (parameter) {
        const auto list = ts_node_parent(owner);
        if (kind(list) != "formal_parameters" || kind(ts_node_parent(list)) != "function_declaration" ||
            !ts_node_eq(field(owner, "type"), annotation)) throw SourceError::unsupported;
    } else if (kind(owner) != "function_declaration" || !ts_node_eq(field(owner, "return_type"), annotation)) {
        throw SourceError::unsupported;
    }

    TSNode first{};
    children(sum, [&](TSNode part) {
        if (ts_node_is_null(first)) first = part;
    });
    if (kind(first) != "type_identifier" && kind(first) != "predefined_type")
        throw SourceError::unsupported;
    const auto leaf = kind(only_operand(literal));
    if (leaf != "null" && !(parameter && leaf == "undefined")) throw SourceError::unsupported;
}

void validate_throw(TSNode node, std::string_view source) {
    const auto value = only_operand(node);
    // The pinned parser accepts line breaks between throw and its operand.
    // Check the original bytes, including comments. It may also tokenize
    // U+2028 or U+2029 as part of the identifier.
    const auto start = ts_node_end_byte(ts_node_child(node, 0));
    const auto end = kind(value) == "identifier" ? ts_node_end_byte(value) : ts_node_start_byte(value);
    const auto gap = source.substr(start, end - start);
    if (gap.find_first_of("\r\n") != gap.npos || gap.contains("\u2028") || gap.contains("\u2029"))
        throw SourceError::syntax;

    if (kind(value) == "identifier" || kind(value) == "string") return;
    if (kind(value) != "new_expression") throw SourceError::unsupported;
    const auto constructor = field(value, "constructor");
    const auto args = field(value, "arguments");
    if (kind(constructor) != "identifier" || text(constructor, source) != "Error" ||
        kind(args) != "arguments" || !ts_node_is_null(field(value, "type_arguments")))
        throw SourceError::unsupported;

    // A template must be the entire message. Its fragments and substitutions
    // are validated during rendering. Concatenation remains quote-only.
    auto message = only_operand(args);
    if (kind(message) == "template_string") return;
    while (kind(message) == "binary_expression") {
        if (kind(field(message, "operator")) != "+" || kind(field(message, "right")) != "string")
            throw SourceError::unsupported;
        message = field(message, "left");
    }
    if (kind(message) != "string") throw SourceError::unsupported;
}

// Only syntax is inspected. The existing renderer handles constructor names,
// references, and arguments in source order without looking up any values.
void validate_construction(TSNode node) {
    const auto parent = ts_node_parent(node);
    if (kind(parent) == "throw_statement") return; // Already checked by validate_throw.
    const bool initializer = kind(parent) == "variable_declarator" && ts_node_eq(field(parent, "value"), node);
    const bool receiver = kind(parent) == "member_expression" && ts_node_eq(field(parent, "object"), node);
    const bool argument = kind(parent) == "arguments" && kind(ts_node_parent(parent)) == "call_expression";
    if (!(initializer || receiver || argument) || !body_value(node) ||
        kind(field(node, "constructor")) != "identifier") throw SourceError::unsupported;
    const auto args = field(node, "arguments");
    const auto types = field(node, "type_arguments");
    if (kind(args) != "arguments") throw SourceError::unsupported;
    if (!ts_node_is_null(types)) {
        if (!initializer) throw SourceError::unsupported;
        unsigned count = 0;
        children(types, [&](TSNode part) {
            if (kind(part) != "predefined_type") throw SourceError::unsupported;
            ++count;
        });
        if (count != 2) throw SourceError::unsupported;
        children(args, [](TSNode) { throw SourceError::unsupported; });
        return;
    }
    const auto operand = kind(only_operand(args));
    if (operand != "identifier" && operand != "call_expression" && operand != "binary_expression")
        throw SourceError::unsupported;
}

// The pinned grammar uses for_in_statement for both operators. Node does
// not add a bare loop binding to its variable_declarator map.
void validate_for_of(TSNode node) {
    auto block = ts_node_parent(node);
    if (kind(block) != "statement_block") throw SourceError::unsupported;
    if (kind(ts_node_parent(block)) == "if_statement")
        block = ts_node_parent(ts_node_parent(block));
    if (kind(block) != "statement_block" || kind(ts_node_parent(block)) != "function_declaration")
        throw SourceError::unsupported;

    const auto right = field(node, "right");
    const auto body = kind(field(node, "body"));
    if (kind(field(node, "kind")) != "const" || kind(field(node, "operator")) != "of" ||
        kind(field(node, "left")) != "identifier" || !ts_node_is_null(field(node, "value")) ||
        (body != "statement_block" && body != "if_statement")) throw SourceError::unsupported;
    // Exclude anonymous tokens such as await, while allowing comments.
    unsigned tokens = 0;
    for (uint32_t i = 0; i < ts_node_child_count(node); ++i)
        if (!skipped(ts_node_child(node, i))) ++tokens;
    if (tokens != 8) throw SourceError::unsupported;
    if (kind(right) != "identifier" && kind(right) != "member_expression" &&
        kind(right) != "call_expression" &&
        !(kind(right) == "binary_expression" && kind(field(right, "operator")) == "??"))
        throw SourceError::unsupported;
}

// Keep the initializer spelling in the signature. Never resolve a name or
// apply a default. Only the pattern is a positional parameter binding.
void validate_parameter_default(TSNode fn, TSNode param, std::string_view source) {
    const auto value = field(param, "value");
    if (ts_node_is_null(value)) return;
    auto owner = ts_node_parent(fn);
    if (kind(owner) == "export_statement") owner = ts_node_parent(owner);
    if (kind(fn) != "function_declaration" || kind(owner) != "program" ||
        kind(field(param, "pattern")) != "identifier") throw SourceError::unsupported;
    const auto annotation = field(param, "type");
    if (!ts_node_is_null(annotation)) {
        const auto type = only_operand(annotation);
        if (kind(type) == "type_identifier" && kind(value) == "object" &&
            ts_node_child_count(value) == 2) return;
        if (kind(type) == "predefined_type" && text(type, source) == "number" &&
            kind(value) == "identifier") return;
    } else if (kind(value) == "number") {
        if (text(value, source).find_first_not_of("0123456789") == std::string::npos) return;
    } else if (kind(value) == "string") {
        const auto fragment = only_operand(value);
        if (kind(fragment) == "string_fragment" &&
            text(fragment, source).find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")
                == std::string::npos) return;
    }
    throw SourceError::unsupported;
}

// Only an unlabelled continue in the consequence of an if immediately
// inside an already validated for-of block. Never cross a function boundary.
void validate_continue(TSNode node) {
    children(node, [](TSNode) { throw SourceError::unsupported; });
    auto arm = node;
    if (kind(ts_node_parent(arm)) == "statement_block") arm = ts_node_parent(arm);
    const auto branch = ts_node_parent(arm);
    if (kind(branch) != "if_statement" || !ts_node_eq(field(branch, "consequence"), arm))
        throw SourceError::unsupported;
    const auto block = ts_node_parent(branch);
    if (kind(block) != "statement_block" || kind(ts_node_parent(block)) != "for_in_statement")
        throw SourceError::unsupported;
}

// The operand is rendered statically like any other call. Check the nearest
// enclosing function, not the async status of a more distant ancestor.
void validate_await(TSNode node) {
    const auto call = only_operand(node);
    if (kind(call) != "call_expression") throw SourceError::unsupported;
    for (uint32_t i = 0; i < ts_node_child_count(call); ++i)
        if (kind(ts_node_child(call, i)) == "?.") throw SourceError::unsupported;
    const auto parent = ts_node_parent(node);
    const auto slot = kind(parent);
    const auto outer = kind(ts_node_parent(parent));
    if (!(slot == "variable_declarator" && ts_node_eq(field(parent, "value"), node) &&
          outer == "lexical_declaration") &&
        !(slot == "expression_statement" && outer == "statement_block") &&
        !(slot == "arguments" && outer == "call_expression") &&
        !(slot == "parenthesized_expression" && (outer == "if_statement" || outer == "member_expression")))
        throw SourceError::unsupported;
    for (auto p = parent; !ts_node_is_null(p); node = p, p = ts_node_parent(p)) {
        const auto type = kind(p);
        if (type == "function_declaration") {
            if (kind(ts_node_child(p, 0)) == "async" && ts_node_eq(field(p, "body"), node)) return;
            throw SourceError::unsupported;
        }
        if (type == "await_expression" || type == "arrow_function" || type == "function_expression" ||
            type == "method_definition" || type == "jsx_expression" || type == "formal_parameters")
            throw SourceError::unsupported;
    }
    throw SourceError::unsupported;
}

class Function {
    std::string_view source;
    std::map<std::string, std::string> params, locals;
    TSNode single{}, parameter_list{}, body_node{};

    void bind_local(TSNode decl) {
        auto id = field(decl, "name");
        if (kind(id) != "identifier") throw SourceError::unsupported;
        locals.try_emplace(text(id, source), "$v" + std::to_string(locals.size()));
    }

    // Node builds one flat local map per extracted body, including nested
    // declarations. It registers lexical siblings before their initializers.
    void collect(TSNode n, unsigned depth) {
        if (depth > 128) throw SourceError::depth;
        const auto type = kind(n);
        if (type == "formal_parameters" && ts_node_is_null(parameter_list)) parameter_list = n;
        if (type == "lexical_declaration") {
            children(n, [&](TSNode child) {
                if (kind(child) == "variable_declarator") bind_local(child);
            });
        } else if (type == "variable_declarator") bind_local(n);
        children(n, [&](TSNode child) { collect(child, depth + 1); });
    }

    // Preserve literal spelling in signatures. Never evaluate an initializer.
    TSNode binding_name(TSNode item, bool shorthand = false) const {
        if (kind(item) == "rest_pattern") {
            // The grammar also parses trailing commas and non-final rests.
            // Check the next concrete token, including unnamed punctuation.
            const auto parent = kind(ts_node_parent(item));
            if (parent != "array_pattern" && parent != "object_pattern")
                throw SourceError::unsupported;
            auto next = ts_node_next_sibling(item);
            while (!ts_node_is_null(next) && skipped(next)) next = ts_node_next_sibling(next);
            if (kind(next) != (parent == "array_pattern" ? "]" : "}"))
                throw SourceError::unsupported;
            TSNode name{};
            children(item, [&](TSNode child) {
                if (!ts_node_is_null(name) || kind(child) != "identifier")
                    throw SourceError::unsupported;
                name = child;
            });
            if (ts_node_is_null(name)) throw SourceError::unsupported;
            return name;
        }
        if (kind(item) == (shorthand ? "object_assignment_pattern" : "assignment_pattern")) {
            const auto value = field(item, "right");
            const auto type = kind(value);
            if (type == "number") {
                const auto digits = text(value, source);
                if (digits.empty() || (digits.size() > 1 && digits.front() == '0') ||
                    digits.find_first_not_of("0123456789") != std::string::npos)
                    throw SourceError::unsupported;
            } else if (type != "true" && type != "false" && type != "null") {
                throw SourceError::unsupported;
            }
            item = field(item, "left");
        }
        if (kind(item) != (shorthand ? "shorthand_property_identifier_pattern" : "identifier"))
            throw SourceError::unsupported;
        return item;
    }

    // Count only object patterns, not AST wrappers. Node keeps destructured
    // names verbatim, so they participate in collision checks but not $p indices.
    void bind_object(TSNode pattern, std::set<std::string>& bound, unsigned depth) const {
        if (depth > 2) throw SourceError::depth;
        bool empty = true;
        children(pattern, [&](TSNode item) {
            empty = false;
            auto binding = item;
            if (kind(item) == "pair_pattern") {
                if (kind(field(item, "key")) != "property_identifier")
                    throw SourceError::unsupported;
                binding = field(item, "value");
                if (kind(binding) == "object_pattern") {
                    bind_object(binding, bound, depth + 1);
                    return;
                }
                binding = binding_name(binding);
            } else {
                binding = binding_name(item, true);
            }
            if (!bound.insert(text(binding, source)).second) throw SourceError::unsupported;
        });
        if (empty) throw SourceError::unsupported;
    }

    void bind_parameters(TSNode fn) {
        // With a bare arrow, normalize.ts searches descendant formal lists
        // before falling back to the single identifier, even inside its body.
        if (!ts_node_is_null(parameter_list)) {
            std::set<std::string> bound;
            children(parameter_list, [&](TSNode param) {
                if (kind(param) != "required_parameter") throw SourceError::unsupported;
                validate_parameter_default(fn, param, source);
                auto pattern = field(param, "pattern");
                if (kind(pattern) == "object_pattern") {
                    bind_object(pattern, bound, 1);
                    return;
                }
                if (kind(pattern) == "array_pattern") {
                    // Only identifiers bind names. Holes and trailing commas
                    // stay in the token stream rendered into the signature.
                    children(pattern, [&](TSNode item) {
                        if (!bound.insert(text(binding_name(item), source)).second)
                            throw SourceError::unsupported;
                    });
                    return;
                }
                if (kind(pattern) != "identifier") throw SourceError::unsupported;
                auto name = text(pattern, source);
                if (!bound.insert(name).second) throw SourceError::unsupported;
                params.emplace(name, "$p" + std::to_string(params.size()));
            });
        } else {
            single = field(fn, "parameter");
            if (kind(fn) != "arrow_function" || kind(single) != "identifier")
                throw SourceError::unsupported;
            params.emplace(text(single, source), "$p0");
        }
    }

    std::string render(TSNode n, bool signature, bool compound = false,
                       bool in_constructor = false) const {
        static const std::set<std::string_view> header{
            "function_declaration", "identifier", "formal_parameters", "required_parameter",
            "type_annotation", "predefined_type", "method_definition", "arrow_function", "function_expression",
            "property_identifier", "private_property_identifier", "accessibility_modifier", "override_modifier"};
        static const std::set<std::string_view> body{
            "statement_block", "return_statement", "lexical_declaration", "variable_declarator",
            "if_statement", "else_clause",
            "identifier", "binary_expression", "parenthesized_expression", "unary_expression",
            "true", "false", "null", "number", "this", "member_expression",
            "property_identifier", "expression_statement", "assignment_expression",
            "function_declaration", "arrow_function", "function_expression", "formal_parameters",
            "required_parameter", "type_annotation", "predefined_type", "variable_declaration",
            "call_expression", "arguments", "array", "super",
            "jsx_element", "jsx_opening_element", "jsx_closing_element", "jsx_self_closing_element",
            "jsx_text", "jsx_expression", "jsx_attribute"};
        const auto type = kind(n);
        if (type == "type_parameters") {
            compound = compound_constraints(n, source);
        } else if (type == "type_annotation") {
            const auto parent = ts_node_parent(n);
            compound = kind(parent) == "required_parameter" ||
                       ts_node_eq(field(parent, "return_type"), n);
        }
        // Node keeps the quote tokens and the fragment node, but drops its
        // spelling. An empty literal has no fragment. Preserve the separate
        // rules for JSX attributes, including multiline attribute text.
        if (!signature && type == "await_expression") {
            validate_await(n);
        } else if (!signature && type == "continue_statement") {
            validate_continue(n);
        } else if (!signature && type == "for_in_statement") {
            validate_for_of(n);
        } else if (signature && kind(ts_node_parent(n)) == "required_parameter" &&
                   ts_node_eq(n, field(ts_node_parent(n), "value"))) {
            // Already checked during binding. Render children and tokens below.
        } else if (signature && type == "string_fragment" && kind(ts_node_parent(n)) == "string" &&
                   kind(ts_node_parent(ts_node_parent(n))) == "required_parameter") {
            return "(string_fragment " + text(n, source) + ")";
        } else if (!signature && type == "string") {
            if (kind(ts_node_parent(n)) != "jsx_attribute" &&
                (!body_value(n) || text(n, source).find_first_of("\\\r\n") != std::string::npos))
                throw SourceError::unsupported;
            const auto count = ts_node_child_count(n);
            if (count != 2 && count != 3) throw SourceError::unsupported;
            const auto quote = kind(ts_node_child(n, 0));
            if ((quote != "'" && quote != "\"") || kind(ts_node_child(n, count - 1)) != quote ||
                (count == 3 && kind(ts_node_child(n, 1)) != "string_fragment"))
                throw SourceError::unsupported;
        } else if (!signature && (type == "ternary_expression" || type == "subscript_expression" ||
                                  type == "undefined")) {
            validate_value_expression(n);
        } else if (!signature && type == "object") {
            validate_object(n);
        } else if (!signature && (type == "pair" || type == "shorthand_property_identifier")) {
            // Node emits a shorthand leaf as-is, without identifier remapping.
            if (kind(ts_node_parent(n)) != "object") throw SourceError::unsupported;
        } else if (!signature && type == "regex") {
            validate_regex(n, source);
        } else if (!signature && (type == "regex_pattern" || type == "regex_flags")) {
            if (kind(ts_node_parent(n)) != "regex") throw SourceError::unsupported;
            return "(" + std::string(type) + ")";
        } else if (!signature && type == "template_string") {
            // Exclude tagged templates and parameter/JSX contexts. Render
            // delimiters and identifiers normally, without evaluating text.
            if (!body_value(n)) throw SourceError::unsupported;
            children(n, [](TSNode part) {
                if (kind(part) != "string_fragment" && kind(part) != "template_substitution")
                    throw SourceError::unsupported;
            });
        } else if (!signature && type == "template_substitution") {
            if (kind(ts_node_parent(n)) != "template_string") throw SourceError::unsupported;
            // Keep the full member tree for Node normalization, including
            // each dot and property node, up to the observed four links.
            validate_dotted_name(only_operand(n), 4);
        } else if (!signature && type == "string_fragment" &&
                   (kind(ts_node_parent(n)) == "string" || kind(ts_node_parent(n)) == "template_string")) {
            return "(string_fragment)";
        } else if (!signature && type == "throw_statement") {
            validate_throw(n, source);
        } else if (!signature && type == "new_expression") {
            if (in_constructor) throw SourceError::unsupported;
            validate_construction(n);
            in_constructor = true;
        } else if (type == "array_pattern") {
            auto parent = ts_node_parent(n);
            if (kind(parent) != "required_parameter" || !ts_node_eq(field(parent, "pattern"), n))
                throw SourceError::unsupported;
        } else if (type == "object_pattern") {
            auto parent = ts_node_parent(n);
            const bool root = kind(parent) == "required_parameter" && ts_node_eq(field(parent, "pattern"), n);
            const bool nested = kind(parent) == "pair_pattern" && ts_node_eq(field(parent, "value"), n);
            if (!root && !nested) throw SourceError::unsupported;
        } else if (type == "object_assignment_pattern" || type == "pair_pattern") {
            if (kind(ts_node_parent(n)) != "object_pattern") throw SourceError::unsupported;
        } else if (type == "rest_pattern" || type == "assignment_pattern") {
            const auto parent = kind(ts_node_parent(n));
            if (parent != "array_pattern" && parent != (type == "rest_pattern" ? "object_pattern" : "pair_pattern"))
                throw SourceError::unsupported;
        } else if (type == "shorthand_property_identifier_pattern") {
            const auto parent = kind(ts_node_parent(n));
            if (parent != "object_pattern" && parent != "object_assignment_pattern")
                throw SourceError::unsupported;
        } else if (signature && type == "literal_type") {
            validate_signature_literal(n);
        } else if (signature && (type == "null" || type == "undefined") &&
                   kind(ts_node_parent(n)) == "literal_type") {
            // Signature leaves retain their spelling, unlike body literals.
            return "(" + std::string(type) + " " + text(n, source) + ")";
        } else if (signature && (type == "number" || type == "true" || type == "false" || type == "null")) {
            const auto parent = kind(ts_node_parent(n));
            if (parent != "assignment_pattern" && parent != "object_assignment_pattern")
                throw SourceError::unsupported;
        } else if (!type_node(type) && !(signature ? header : body).contains(type) &&
                   !checked_compound(n, compound))
            throw SourceError::unsupported;
        if (type == "if_statement") validate_if(n);
        if (type.starts_with("jsx_")) validate_jsx(n, source);
        if (!signature && type == "type_identifier") return "(sym " + text(n, source) + ")";
        if (type == "accessibility_modifier" && kind(ts_node_parent(n)) != "method_definition")
            throw SourceError::unsupported;
        if (type == "identifier") {
            if (signature && ts_node_eq(n, single)) return "(param-name $p0)";
            auto name = text(n, source);
            if (signature && kind(ts_node_parent(n)) == "required_parameter" &&
                ts_node_eq(n, field(ts_node_parent(n), "pattern")))
                return "(param-name " + params.at(name) + ")";
            if (!signature) {
                if (auto it = locals.find(name); it != locals.end()) name = it->second;
                else if (auto p = params.find(name); p != params.end()) name = p->second;
                return "(id " + name + ")";
            }
        }
        if (!signature && (type == "true" || type == "false" || type == "null" || type == "this"))
            return "(lit " + text(n, source) + ")";
        std::string parts;
        const auto count = ts_node_child_count(n);
        for (uint32_t i = 0; i < count; ++i) {
            const auto child = ts_node_child(n, i);
            if (skipped(child) || (signature && ts_node_eq(child, body_node))) continue;
            if (type == "method_definition" && !ts_node_is_named(child) &&
                kind(child) != "static" && kind(child) != "async" &&
                kind(child) != "get" && kind(child) != "set") throw SourceError::unsupported;
            if (type == "statement_block" && kind(child) == "statement_block")
                throw SourceError::unsupported;
            // The pinned grammar emits optional calls with an anonymous token.
            if (in_constructor && kind(child) == "?.") throw SourceError::unsupported;
            if (ts_node_is_named(child)) parts += " " + render(child, signature, compound, in_constructor);
            else parts += " (t " + text(child, source) + ")";
        }
        // Node's LITERAL_TYPES does not contain TypeScript's 'number'.
        // Its value falls through to the generic leaf spelling "(number)".
        if (parts.empty() && signature) parts = " " + text(n, source);
        return "(" + std::string(type) + parts + ")";
    }

public:
    explicit Function(std::string_view input) : source(input) {}

    void append(Definitions& out, TSNode fn, std::string_view path,
                const std::string& scope, std::string name) {
        body_node = field(fn, "body");
        if (ts_node_is_null(body_node)) throw SourceError::unsupported;
        parameter_list = field(fn, "parameters");
        collect(fn, 1);
        bind_parameters(fn);
        auto signature = "(sig (scope " + scope + ") " + render(fn, true) + ")";
        auto body = render(body_node, false);
        // extract.ts only takes block bodies. Validate expression bodies too:
        // silently skipping an expression containing a nested function loses IDs.
        if (kind(body_node) != "statement_block") {
            if (kind(fn) != "arrow_function") throw SourceError::unsupported;
            visit(out, body_node, path, scope);
            return;
        }
        auto ids = make_anchors(body, signature, path);
        if (!ids) throw SourceError::digest;
        NormalizedFunction normalized{std::move(signature), std::move(body), name,
                                      scope.empty() ? name : scope + "::" + name};
        out.add({std::move(normalized), std::move(*ids), ts_node_start_point(fn).row},
                fn, body_node, source);
        // emit parent first. Only declaration and method ancestors extend scope.
        const auto nested_scope = kind(fn) == "function_declaration" || kind(fn) == "method_definition"
            ? out.items.back().anchor.normalized.qualified_name : scope;
        visit(out, body_node, path, nested_scope);
    }

    void callbacks(Definitions& out, TSNode statement, std::string_view path) {
        if (ts_node_named_child_count(statement) != 1 ||
            kind(ts_node_named_child(statement, 0)) != "call_expression") throw SourceError::unsupported;
        collect(statement, 1);
        render(statement, false); // reject unsupported surrounding syntax too
        visit(out, statement, path, {});
    }

private:
    void visit(Definitions& out, TSNode node, std::string_view path, const std::string& scope) {
        auto type = kind(node);
        if (type == "function_declaration" || type == "function_expression" || type == "arrow_function") {
            auto name = field(node, "name");
            auto parent = ts_node_parent(node);
            if (ts_node_is_null(name) && kind(parent) == "variable_declarator")
                name = field(parent, "name");
            if (!ts_node_is_null(name) && kind(name) != "identifier") throw SourceError::unsupported;
            if (ts_node_is_null(name) && type == "function_declaration") throw SourceError::unsupported;
            Function(source).append(out, node, path, scope,
                                    ts_node_is_null(name) ? "<anonymous>" : text(name, source));
            return;
        }
        children(node, [&](TSNode child) { visit(out, child, path, scope); });
    }
};

void class_member(Definitions& out, TSNode member, std::string_view source,
                  std::string_view path, const std::string& scope) {
    auto name = field(member, "name");
    if (kind(member) == "method_definition" &&
        (kind(name) == "property_identifier" || kind(name) == "private_property_identifier")) {
        Function(source).append(out, member, path, scope, text(name, source));
        return;
    }
    if (kind(member) != "public_field_definition" || kind(name) != "property_identifier")
        throw SourceError::unsupported;
    auto value = field(member, "value");
    children(member, [&](TSNode child) {
        if (ts_node_eq(child, name) || ts_node_eq(child, value) ||
            kind(child) == "accessibility_modifier") return;
        if (kind(child) != "type_annotation") throw SourceError::unsupported;
        validate_type(child);
    });
    if (kind(value) == "arrow_function") {
        // Only a variable_declarator supplies the extracted arrow name.
        Function(source).append(out, value, path, scope, "<anonymous>");
    } else if (!ts_node_is_null(value) && kind(value) != "number" &&
               kind(value) != "true" && kind(value) != "false") {
        throw SourceError::unsupported;
    }
}

// In the pinned grammar the type-only and Flow modifiers are anonymous
// tokens. A binding literally named "type" is a named identifier instead.
bool type_modifier(TSNode node) {
    bool result = false;
    for (uint32_t i = 0; i < ts_node_child_count(node); ++i) {
        auto token = ts_node_child(node, i);
        if (ts_node_is_named(token)) continue;
        if (kind(token) == "typeof") throw SourceError::unsupported;
        if (kind(token) == "type") result = true;
    }
    return result;
}

// Imports do not contribute definitions. Only omit validated, static module
// declarations. Never follow a module specifier or skip an arbitrary subtree.
void validate_import(TSNode statement, bool jsx) {
    const bool type_only = type_modifier(statement);
    auto source = field(statement, "source");
    if (kind(source) != "string" || (jsx && type_only)) throw SourceError::unsupported;
    unsigned fragments = 0;
    children(source, [&](TSNode part) {
        if (kind(part) != "string_fragment") throw SourceError::unsupported;
        ++fragments;
    });
    if (!fragments) throw SourceError::unsupported;

    unsigned bindings = 0;
    children(statement, [&](TSNode clause) {
        if (ts_node_eq(clause, source)) return;
        if (kind(clause) != "import_clause") throw SourceError::unsupported;
        children(clause, [&](TSNode binding) {
            ++bindings;
            if (kind(binding) == "identifier") return;
            if (kind(binding) == "namespace_import") {
                children(binding, [](TSNode id) {
                    if (kind(id) != "identifier") throw SourceError::unsupported;
                });
                return;
            }
            if (kind(binding) != "named_imports") throw SourceError::unsupported;
            children(binding, [&](TSNode spec) {
                if (kind(spec) != "import_specifier" ||
                    (type_modifier(spec) && (type_only || jsx)) ||
                    kind(field(spec, "name")) != "identifier")
                    throw SourceError::unsupported;
                auto alias = field(spec, "alias");
                if (!ts_node_is_null(alias) && kind(alias) != "identifier")
                    throw SourceError::unsupported;
            });
        });
    });
    // A type-only declaration cannot be side-effect-only or combine a
    // default binding with another clause.
    if (type_only && bindings != 1) throw SourceError::unsupported;
}

void declaration(Definitions& out, TSNode node, std::string_view source, std::string_view path) {
    if (kind(node) == "function_declaration") {
        auto name = field(node, "name");
        if (kind(name) != "identifier") throw SourceError::unsupported;
        Function(source).append(out, node, path, {}, text(name, source));
    } else if (kind(node) == "class_declaration") {
        auto name = field(node, "name");
        auto body = field(node, "body");
        if (kind(name) != "type_identifier" || kind(body) != "class_body")
            throw SourceError::unsupported;
        TypeScriptClass decl{text(name, source), {}, out.items.size(), 0};
        children(node, [&](TSNode child) {
            if (ts_node_eq(child, name) || ts_node_eq(child, body)) return;
            if (kind(child) == "type_parameters")
                validate_type(child, compound_constraints(child, source));
            else if (kind(child) == "class_heritage") decl.bases = script_bases(child, source);
            else throw SourceError::unsupported;
        });
        children(body, [&](TSNode member) { class_member(out, member, source, path, decl.name); });
        decl.count = out.items.size() - decl.first;
        out.classes.push_back(std::move(decl));
    } else if (kind(node) == "expression_statement") {
        Function(source).callbacks(out, node, path);
    } else if (kind(node) == "lexical_declaration" || kind(node) == "variable_declaration") {
        children(node, [&](TSNode binding) {
            auto name = field(binding, "name");
            auto value = field(binding, "value");
            if (kind(binding) != "variable_declarator" || kind(name) != "identifier" ||
                (kind(value) != "arrow_function" && kind(value) != "function_expression"))
                throw SourceError::unsupported;
            children(binding, [&](TSNode child) {
                if (!ts_node_eq(child, name) && !ts_node_eq(child, value)) throw SourceError::unsupported;
            });
            const auto explicit_name = field(value, "name");
            if (!ts_node_is_null(explicit_name)) {
                if (kind(explicit_name) != "identifier") throw SourceError::unsupported;
                name = explicit_name;
            }
            Function(source).append(out, value, path, {}, text(name, source));
        });
    } else {
        throw SourceError::unsupported;
    }
}
}

std::expected<TypeScriptFile, SourceError>
typescript_file(std::string_view source, std::string_view location) try {
    const auto dot = location.rfind('.');
    if (dot == location.npos) return std::unexpected(SourceError::unsupported);
    std::string ext(location.substr(dot));
    for (auto& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    const TSLanguage* language = nullptr;
    if (ext == ".ts") language = tree_sitter_typescript();
#ifdef ANATOMIA_TSX
    if (ext == ".tsx" || ext == ".jsx") language = tree_sitter_tsx();
#endif
    if (!language) return std::unexpected(SourceError::unsupported);
    auto tree = detail::parse_tree(source, location, language);
    if (!tree) return std::unexpected(tree.error());
    Definitions result;
    children(ts_tree_root_node(tree->get()), [&](TSNode node) {
        if (kind(node) == "import_statement") {
            validate_import(node, ext == ".jsx");
            return;
        }
        if (kind(node) == "export_statement") {
            auto decl = field(node, "declaration");
            children(node, [&](TSNode child) {
                if (!ts_node_eq(child, decl)) throw SourceError::unsupported;
            });
            node = decl;
        }
        declaration(result, node, source, location);
    });
    return TypeScriptFile{std::move(result.items), std::move(result.classes)};
} catch (SourceError error) {
    return std::unexpected(error);
}

void TypeScriptRegistry::add(const TypeScriptFile& file) {
    for (const auto& decl : file.classes) {
        auto& direct = bases[decl.name];
        for (const auto& base : decl.bases) unique_push(direct, base);
        for (std::size_t i = 0; i < decl.count; ++i) {
            const auto& fn = file.items.at(decl.first + i).anchor;
            unique_push(methods[decl.name][fn.normalized.name], fn.anchors.id);
        }
    }
}

std::vector<std::string> TypeScriptRegistry::resolve_method(
    const std::string& type, const std::string& method) const {
    // TypeRegistry.resolveMethod uses a stack, including all override candidates.
    std::vector<std::string> pending{type}, ids;
    std::set<std::string> seen;
    while (!pending.empty()) {
        auto current = std::move(pending.back());
        pending.pop_back();
        if (!seen.insert(current).second) continue;
        if (auto owner = methods.find(current); owner != methods.end()) {
            if (auto found = owner->second.find(method); found != owner->second.end())
                for (const auto& id : found->second) unique_push(ids, id);
        }
        if (auto direct = bases.find(current); direct != bases.end())
            pending.insert(pending.end(), direct->second.begin(), direct->second.end());
    }
    return ids;
}

std::expected<std::vector<TypeScriptDefinition>, SourceError>
typescript_definitions(std::string_view source, std::string_view location) {
    auto file = typescript_file(source, location);
    if (!file) return std::unexpected(file.error());
    return std::move(file->items);
}

std::expected<TranslationUnit, SourceError>
typescript_unit(std::string_view source, std::string_view location) {
    auto defs = typescript_definitions(source, location);
    if (!defs) return std::unexpected(defs.error());
    TranslationUnit result;
    result.reserve(defs->size());
    for (auto& def : *defs) result.push_back(std::move(def.anchor));
    return result;
}
}
