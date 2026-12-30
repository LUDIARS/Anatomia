import assert from "node:assert/strict";

// One record per line. Only leaves require text. Literal contents are opaque.
export function project(node) {
  const children = node.type === "string_literal" ? [] : node.children.filter(Boolean);
  const text = children.length ? "" : node.text;
  assert(!/[\x00-\x1f]/.test(text));
  return [node.type, +node.isNamed, +node.isExtra, JSON.stringify(text),
    children.length, ...children.flatMap(project)];
}

// Preserve the exact UTF-8 bytes, including CRLF, without embedding source in C++.
export function sourceInputs(cases) {
  return cases.map(([name, source]) => name + " " +
    (Buffer.from(source, "utf8").toString("hex") || "-") + "\n").join("");
}
