import { describe, expect, it } from "vitest";
import { rulesOf } from "./helpers.js";

describe("memory rules (Rust-style ownership)", () => {
  it("flags raw new/delete and C allocation, not placement new or make_unique", async () => {
    const src = [
      "void f(void* buf) {",
      "  int* p = new int(1);",
      "  delete p;",
      "  void* m = malloc(4);",
      "  std::free(m);",
      "  auto q = std::make_unique<int>(2);",
      "  new (buf) int(3);",
      "}",
    ].join("\n");
    expect(await rulesOf(src, "memory/")).toEqual([
      "memory/raw-new@2",
      "memory/raw-delete@3",
      "memory/c-allocation@4",
      "memory/c-allocation@5",
    ]);
  });

  it("flags the first use after std::move but not a reassignment or reset", async () => {
    const used = "void f(std::string s) {\n  take(std::move(s));\n  print(s);\n}";
    expect(await rulesOf(used, "memory/use-after-move")).toEqual(["memory/use-after-move@3"]);

    const reassigned = "void f(std::string s) {\n  take(std::move(s));\n  s = \"new\";\n  print(s);\n}";
    expect(await rulesOf(reassigned, "memory/use-after-move")).toEqual([]);

    const cleared = "void f(std::vector<int> v) {\n  take(std::move(v));\n  v.clear();\n  print(v);\n}";
    expect(await rulesOf(cleared, "memory/use-after-move")).toEqual([]);
  });

  it("does not treat a later same-named declaration as the moved variable", async () => {
    const src = [
      "void f(std::vector<Pass>& out) {",
      "  { Pass p; out.push_back(std::move(p)); }",
      "  { Pass p; p.name = \"b\"; out.push_back(std::move(p)); }",
      "}",
    ].join("\n");
    expect(await rulesOf(src, "memory/use-after-move")).toEqual([]);
  });

  it("does not flag text after a move whose block returns right away", async () => {
    const src = [
      "bool read(std::string& out) {",
      "  std::string s;",
      "  while (more()) {",
      "    if (done()) { out = std::move(s); return true; }",
      "    s.push_back(next());",
      "  }",
      "  return false;",
      "}",
    ].join("\n");
    expect(await rulesOf(src, "memory/use-after-move")).toEqual([]);
  });

  it("does not pair a move and a use in exclusive if/else arms", async () => {
    const src = "void f(std::string s, bool c) {\n  if (c) { take(std::move(s)); } else { print(s); }\n}";
    expect(await rulesOf(src, "memory/use-after-move")).toEqual([]);
  });

  it("separates moves in early return expressions from the success path", async () => {
    const src = [
      "Result unwrap(Result item) {",
      "  if (!item) return Unexpected(std::move(item).error());",
      "  if (empty(item)) { return fallback(std::move(item)); }",
      "  return consume(*item);",
      "}",
    ].join("\n");
    expect(await rulesOf(src, "memory/use-after-move")).toEqual([]);
  });

  it("reports a reachable use before a later return, including inside the return expression", async () => {
    const src = [
      "int first(Item x) {",
      "  take(std::move(x));",
      "  inspect(x);",
      "  return 0;",
      "}",
      "int second(Item x) {",
      "  return (take(std::move(x)),",
      "          inspect(x));",
      "}",
      "int third(Item x, bool stop) {",
      "  take(std::move(x));",
      "  if (stop) return 0;",
      "  return inspect(x);",
      "}",
    ].join("\n");
    expect(await rulesOf(src, "memory/use-after-move")).toEqual([
      "memory/use-after-move@3", "memory/use-after-move@8", "memory/use-after-move@13",
    ]);
  });

  it("proves a loop's fallback is exclusive but still checks uses beyond it", async () => {
    const src = [
      "void put(Item x) {",
      "  bool placed = false;",
      "  for (auto& entry : entries) {",
      "    if (!matches(entry)) continue;",
      "    if (!placed) { entry.value = std::move(x); placed = true; }",
      "  }",
      "  if (!placed) insert(std::move(x));",
      "}",
    ].join("\n");
    expect(await rulesOf(src, "memory/use-after-move")).toEqual([]);
    const used = src.replace("insert(std::move(x));", "inspect(x);\n  inspect(x);");
    expect(await rulesOf(used, "memory/use-after-move")).toEqual(["memory/use-after-move@8"]);
  });

  it.each([
    ["for (int i = 0; i < 2; ++i)", "i == 0", ""],
    ["for (auto& entry : entries)", "matches(entry)", ""],
    ["while (more())", "first()", ""],
    ["do", "first()", " while (more());"],
  ])("reports reuse when %s recreates the flag on the next iteration", async (loop, move, end) => {
    const src = [
      "void put(Item x) {",
      "  " + loop + " {",
      "    bool done = false;",
      "    if (" + move + ") { take(std::move(x)); done = true; }",
      "    if (!done) inspect(x);",
      "  }" + end,
      "}",
    ].join("\n");
    expect(await rulesOf(src, "memory/use-after-move")).toEqual(["memory/use-after-move@5"]);
  });

  it("checks the outer loop even when the flag survives the inner loop", async () => {
    const src = [
      "void put(Item x) {",
      "  while (more()) {",
      "    bool available = true;",
      "    for (auto& entry : entries) {",
      "      if (matches(entry)) { take(std::move(x)); available = false; }",
      "    }",
      "    if (available) inspect(x);",
      "  }",
      "}",
    ].join("\n");
    expect(await rulesOf(src, "memory/use-after-move")).toEqual(["memory/use-after-move@7"]);
  });

  it("checks a for initializer that runs again on entry from an outer loop", async () => {
    const src = [
      "void put(Item x) {",
      "  for (auto& group : groups) {",
      "    for (bool done = false; more(group); ) {",
      "      if (first()) { take(std::move(x)); done = true; }",
      "      if (!done) inspect(x);",
      "    }",
      "  }",
      "}",
    ].join("\n");
    expect(await rulesOf(src, "memory/use-after-move")).toEqual(["memory/use-after-move@5"]);
    const single = src.replace("for (auto& group : groups)", "").replace("more(group)", "more()");
    expect(await rulesOf(single, "memory/use-after-move")).toEqual([]);
  });

  it("distinguishes successive range variables and reports a reuse within a single iteration", async () => {
    const src = [
      "int collect() {",
      "  for (auto& line : first) take(std::move(line));",
      "  for (auto& line : last) {",
      "    take(std::move(line));",
      "    inspect(line);",
      "  }",
      "  return 0;",
      "}",
    ].join("\n");
    expect(await rulesOf(src, "memory/use-after-move")).toEqual(["memory/use-after-move@5"]);
  });

  it("keeps the outer binding in a range initializer and after the loop", async () => {
    const src = [
      "void read(Items items, Item value) {",
      "  take(std::move(items));",
      "  take(std::move(value));",
      "  for (auto& items : items) inspect(items);",
      "  for (auto& value : other) inspect(value);",
      "  inspect(value);",
      "}",
    ].join("\n");
    expect(await rulesOf(src, "memory/use-after-move")).toEqual(["memory/use-after-move@4", "memory/use-after-move@6"]);
  });

  it("keeps uses in a handler when returning a moved value can throw", async () => {
    const src = [
      "int f(Item value) {",
      "  try { return convert(std::move(value)); }",
      "  catch (...) { return recover(value); }",
      "}",
    ].join("\n");
    expect(await rulesOf(src, "memory/use-after-move")).toEqual(["memory/use-after-move@3"]);
  });

  it.each([
    ["conditional write", "if (ok) done = true;", "!done"],
    ["later reset", "done = true; done = false;", "!done"],
    ["possible mutation", "done = true; change(done);", "!done"],
    ["same branch", "done = true;", "done"],
    ["compound condition", "done = true;", "!done || ok"],
    ["shadowed flag", "done = true;", "bool done = false; !done"],
  ])("keeps a reachable use with a %s", async (_, update, condition) => {
    const src = [
      "void put(Item x, bool ok) {",
      "  bool done = false;",
      "  if (!done) { take(std::move(x)); " + update + " }",
      "  if (" + condition + ") inspect(x);",
      "}",
    ].join("\n");
    expect(await rulesOf(src, "memory/use-after-move")).toEqual(["memory/use-after-move@4"]);
  });

  it("flags returning a pointer or reference to a local, not to a static or a parameter reference", async () => {
    const src = [
      "int* a() { int x = 1; return &x; }",
      "int& b() { int y = 2; return y; }",
      "int& c() { static int z = 3; return z; }",
      "int& d(int& r) { return r; }",
      "const std::string& e(std::string v) { return v; }",
    ].join("\n");
    expect(await rulesOf(src, "memory/dangling-return")).toEqual([
      "memory/dangling-return@1",
      "memory/dangling-return@2",
      "memory/dangling-return@5",
    ]);
  });

  it("flags reinterpret_cast, const_cast and C-style pointer casts, not static_cast", async () => {
    const src = [
      "void f(long v, const int* c) {",
      "  auto p = reinterpret_cast<int*>(v);",
      "  auto q = const_cast<int*>(c);",
      "  auto r = (char*)c;",
      "  auto s = static_cast<int>(v);",
      "}",
    ].join("\n");
    expect(await rulesOf(src, "memory/unsafe-cast")).toEqual([
      "memory/unsafe-cast@2",
      "memory/unsafe-cast@3",
      "memory/unsafe-cast@4",
    ]);
  });
});
