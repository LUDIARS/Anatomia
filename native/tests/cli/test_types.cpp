// Domain: platform-foundation
#include "common/types.hpp"

#include <lapilli/test/check.hpp>

#include <array>
#include <memory>
#include <string>
#include <variant>

namespace anatomia {

LAPILLI_TEST("AST identity, repeated fields, null slots and subtree order survive a bundle copy") {
    ContextBundle bundle;
    {
        auto tree = std::make_shared<std::array<AstNode, 3>>();
        auto& [root, lhs, rhs] = *tree;
        root.type = lhs.type = rhs.type = "identifier";
        lhs.parent = rhs.parent = &root;
        root.children = {&lhs, nullptr, &rhs};
        root.named_children = {&lhs, &rhs};
        root.fields.set("declarator", root.named_children);
        bundle.exemplars.emplace_back().body_ast = std::shared_ptr<const AstNode>{tree, &root};
    }
    const auto copy = bundle;
    bundle.exemplars.clear();
    const auto& node = *copy.exemplars.front().body_ast;
    LAPILLI_CHECK_EQ(node.child_count(), 3U);
    LAPILLI_CHECK(node.child(1) == nullptr);
    LAPILLI_CHECK(node.child(3) == nullptr);
    LAPILLI_CHECK_EQ(node.child_for_field_name("declarator"), node.child(0));
    LAPILLI_CHECK_EQ(node.children_for_field_name("declarator").size(), 2U);
    LAPILLI_CHECK_EQ(node.children_for_field_name("declarator")[1], node.child(2));
    LAPILLI_CHECK(node.child_for_field_name("missing") == nullptr);
    LAPILLI_CHECK_EQ(node.child(2)->parent, &node);
    const AstNode::Children expected{&node, node.child(0), node.child(2)};
    LAPILLI_CHECK_EQ(node.descendants_of_type("identifier"), expected);
}

LAPILLI_TEST("cache records distinguish absent, checked-null and populated entries") {
    FunctionNode fn;
    LAPILLI_CHECK(std::holds_alternative<std::monostate>(fn.edge_info));
    fn.edge_info = nullptr;
    LAPILLI_CHECK(std::holds_alternative<std::nullptr_t>(fn.edge_info));
    fn.edge_info = FunctionEdgeInfo{.anchor_id = {"755a1202927fe9e6"}};
    auto& symbols = std::get<FunctionEdgeInfo>(fn.edge_info).symbol_types;
    symbols.set("z", "First");
    symbols.set("a", "Second");
    symbols.set("z", "Replacement");
    LAPILLI_CHECK_EQ(symbols.begin()->first, "z");
    LAPILLI_CHECK_EQ(symbols.begin()->second, "Replacement");
    auto& matches = fn.template_matches.emplace();
    matches.set("checked", std::nullopt);
    LAPILLI_CHECK(matches.get("unchecked") == nullptr);
    LAPILLI_CHECK(matches.has("checked"));
    LAPILLI_CHECK(!matches.get("checked")->has_value());
}

LAPILLI_TEST("nested predicates remain typed when a context bundle is copied") {
    const Predicate leaf{Predicate::TemplatePredicate{.template_id = "example"}};
    const Predicate negated{Predicate::Not{leaf}};
    ContextBundle bundle;
    bundle.applicable_rules.emplace_back().predicate = Predicate{Predicate::And{{leaf, negated}}};
    const auto copy = bundle;
    const auto& root = copy.applicable_rules.front().predicate;
    const auto& children = std::get<Predicate::And>(root.value).children;
    LAPILLI_CHECK_EQ(children.size(), 2U);
    const auto& child = *std::get<Predicate::Not>(children.back().value).child;
    LAPILLI_CHECK_EQ(std::get<Predicate::TemplatePredicate>(child.value).template_id, "example");
}

} // namespace anatomia
