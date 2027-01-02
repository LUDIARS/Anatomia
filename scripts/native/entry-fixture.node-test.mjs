import assert from "node:assert/strict";
import test from "node:test";
import { mask, root } from "./entry-fixture.mjs";

const fixture = "D:\\temporary\\entry-123";

test("masks known roots in plain and JSON output", () => {
  assert.equal(mask(fixture, fixture), "<CASE>");
  assert.equal(mask(fixture + "\\market", fixture), "<CASE>/market");
  assert.equal(mask(JSON.stringify({ path: fixture + "\\market\\source.ts" }), fixture),
    JSON.stringify({ path: "<CASE>/market/source.ts" }));
  assert.equal(mask(JSON.stringify({ path: fixture }), fixture), '{"path":"<CASE>"}');
  const quoted = "path: " + String.fromCharCode(96);
  const diagnostic = quoted + "/tmp/entry-123/market/mix\x27\"" + String.fromCharCode(96);
  assert.equal(mask(diagnostic, "/tmp/entry-123"), diagnostic.replace("/tmp/entry-123", "<CASE>"));
  assert.equal(mask(root + "/lib/aiformat", fixture), "<ANATOMIA>/lib/aiformat");
});

test("does not mask a sibling, unrelated path or an embedded mention in JSON", () => {
  for (const path of [fixture + "-other\\source.ts", "C:\\unrelated\\source.ts", "note: " + fixture]) {
    const json = JSON.stringify({ path });
    assert.equal(mask(json, fixture), json);
  }
  assert.equal(mask(fixture + "-other\\source.ts", fixture), fixture + "-other\\source.ts");
  assert.equal(mask(root + "-other/lib/aiformat", fixture), root + "-other/lib/aiformat");
  assert.equal(mask("prefix" + fixture + "\\source.ts", fixture), "prefix" + fixture + "\\source.ts");
  assert.notEqual(mask(fixture + "\\left.ts", fixture), mask(fixture + "\\right.ts", fixture));
});

test("handles nested JSON and preserves escapes outside the path", () => {
  const serialized = JSON.stringify({ message: JSON.stringify({ path: fixture + "\\日本 語\\file.ts", text: "abc\nx\\y" }) });
  assert.deepEqual(JSON.parse(JSON.parse(mask(serialized, fixture)).message),
    { path: "<CASE>/日本 語/file.ts", text: "abc\nx\\y" });
  const nested = { obj: { path: fixture + "/market\\a.ts" }, text: "unchanged\n" };
  assert.deepEqual(JSON.parse(mask(JSON.stringify(nested), fixture)),
    { obj: { path: "<CASE>/market/a.ts" }, text: "unchanged\n" });
});

test("preserves punctuation and spaces in sibling names", () => {
  for (const [base, separator] of [[fixture, "\\"], ["/tmp/entry-123", "/"]]) {
    for (const suffix of ["-other", ",other", " copy", ";backup", ")old"]) {
      const sibling = base + suffix + separator + "source.ts";
      assert.equal(mask(sibling, base), sibling);
      assert.equal(mask(JSON.stringify({ path: sibling }), base), JSON.stringify({ path: sibling }));
      const nested = JSON.stringify(JSON.stringify({ path: sibling }));
      assert.equal(mask(nested, base), nested);
    }
  }
  const mention = JSON.stringify({ note: "look at /tmp/entry-123/source.ts" });
  assert.equal(mask(mention, "/tmp/entry-123"), mention);
  assert.equal(mask("Review of " + fixture + "\\market", fixture), "Review of <CASE>/market");
  assert.equal(mask(JSON.stringify({ path: "D:/temporary/entry-123/market" }), fixture),
    '{"path":"<CASE>/market"}');
});

test("masks a quoted filename in a JSON filesystem error", () => {
  const base = "/tmp/entry-123";
  const error = path => JSON.stringify({ error: "scene manifest unavailable: ENOENT: no such file or directory, open '" + path + "'" });
  assert.equal(mask(error(base + "/market/manifest.json"), base), error("<CASE>/market/manifest.json"));
  assert.equal(mask(error(base + ",other/market/manifest.json"), base), error(base + ",other/market/manifest.json"));
});
