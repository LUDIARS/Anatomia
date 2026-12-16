import assert from "node:assert/strict";

// One record per line. Only leaves require text. Literal contents are opaque.
export function project(node) {
  const children = node.type === "string_literal" ? [] : node.children.filter(Boolean);
  const text = children.length ? "" : node.text;
  assert(!/[\x00-\x1f]/.test(text));
  return [node.type, +node.isNamed, +node.isExtra, JSON.stringify(text),
    children.length, ...children.flatMap(project)];
}
