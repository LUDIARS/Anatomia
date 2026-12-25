import { describe, it, expect } from "vitest";
import { extractFunctions } from "../extract.js";
import { normalize } from "../normalize.js";
import { MAX_SYNTAX_DEPTH, parse, SyntaxTooDeepError } from "../parser.js";

const CPP = "int add(int a, int b) {\n  return a + b;\n}";
const CS =
  "class C {\n  public int Add(int a, int b) { return a + b; }\n}";

describe("T03 parser", () => {
  it("parses C++ into a non-error tree with a function_definition", async () => {
    const tree = await parse(CPP, "cpp");
    expect(tree.rootNode.hasError).toBe(false);
    const fns = tree.rootNode.descendantsOfType("function_definition");
    expect(fns.length).toBe(1);
    tree.delete();
  });

  it("parses C# into a non-error tree with a method_declaration", async () => {
    const tree = await parse(CS, "c_sharp");
    expect(tree.rootNode.hasError).toBe(false);
    const methods = tree.rootNode.descendantsOfType("method_declaration");
    expect(methods.length).toBe(1);
    tree.delete();
  });

  it("is idempotent across repeated init (cached language)", async () => {
    const a = await parse(CPP, "cpp");
    const b = await parse(CPP, "cpp");
    expect(a.rootNode.type).toBe(b.rootNode.type);
    a.delete();
    b.delete();
  });

  it("refuses a tree deeper than the analysis can walk, and accepts one just below", async () => {
    const nested = (depth: number): string => `int f() { return ${"(".repeat(depth)}1${")".repeat(depth)}; }`;
    await expect(parse(nested(MAX_SYNTAX_DEPTH), "cpp")).rejects.toBeInstanceOf(SyntaxTooDeepError);
    const tree = await parse(nested(MAX_SYNTAX_DEPTH - 10), "cpp");
    const [fn] = extractFunctions(tree, nested(MAX_SYNTAX_DEPTH - 10));
    expect(normalize(fn!.bodyAst!)).toContain("parenthesized_expression");
    tree.delete();
  });
});
