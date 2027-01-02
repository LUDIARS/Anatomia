import { beforeAll, describe, expect, it } from "vitest";
import { parse } from "../../dag/parser.js";
import { extractFunctions } from "../../dag/extract.js";
import { normalize } from "../../dag/normalize.js";
import { assignAnchorId } from "../../dag/hash.js";
import { buildFileNode } from "../../dag/merkle.js";
import type { AnalysisContext } from "../../core.js";
import type { AnchorId } from "../../types.js";
import { buildGraph, extractEdgeInfo } from "../build.js";
import { callerClosure } from "../caller-closure.js";
import { InMemoryCodeGraph } from "../in-memory.js";
import { callersOf } from "../symbol-lookup.js";

// base ← left/right ← top (diamond), and loop calls itself.
const SRC = `
int base() { return 1; }
int left() { return base() + 1; }
int right() { return base() + 2; }
int top() { return left() + right(); }
int loop(int n) { return n ? loop(n - 1) : base(); }
int alone() { return 9; }
`;

let ctx: AnalysisContext;
const anchorOf = (name: string): AnchorId => ctx.functions.find((fn) => fn.name === name)!.id!;
const named = (anchors: AnchorId[] | undefined): string[] =>
  (anchors ?? []).map((id) => ctx.functions.find((fn) => fn.id === id)!.name).sort();

beforeAll(async () => {
  const tree = await parse(SRC, "cpp");
  const functions = extractFunctions(tree, SRC, "/repo/src/main.cpp");
  for (const fn of functions) assignAnchorId(fn, normalize(fn.bodyAst!));
  const file = buildFileNode("/repo/src/main.cpp", functions);
  const edgeInfo = extractEdgeInfo([file]);
  tree.delete();
  ctx = { repoPath: "/repo", graph: new InMemoryCodeGraph(buildGraph([file], edgeInfo)), files: [file], functions };
});

/** What a consumer had to do before: one `callers` lookup per symbol, level by level. */
async function walkedByLookups(anchor: AnchorId, depth: number): Promise<AnchorId[]> {
  const seen = new Set<AnchorId>();
  let frontier = [anchor];
  for (let level = 0; level < depth && frontier.length > 0; level++) {
    const next: AnchorId[] = [];
    for (const current of frontier) {
      for (const hit of await callersOf(ctx, ctx.graph, current, 1000)) {
        if (hit.anchor === null || seen.has(hit.anchor)) continue;
        seen.add(hit.anchor);
        next.push(hit.anchor);
      }
    }
    frontier = next;
  }
  return [...seen].sort();
}

describe("callerClosure", () => {
  it("walks calls edges backwards up to the requested depth", async () => {
    const base = anchorOf("base");
    expect(named((await callerClosure(ctx.graph, [base], 1))[base])).toEqual(["left", "loop", "right"]);
    expect(named((await callerClosure(ctx.graph, [base], 2))[base])).toEqual(["left", "loop", "right", "top"]);
    expect((await callerClosure(ctx.graph, [base], 0))[base]).toEqual([]);
  });

  it("equals repeated callers lookups for every function and depth", async () => {
    const anchors = ctx.functions.map((fn) => fn.id!);
    for (const depth of [0, 1, 2, 3]) {
      const closure = await callerClosure(ctx.graph, anchors, depth);
      expect(Object.keys(closure)).toEqual([...new Set(anchors)].sort());
      for (const anchor of anchors) expect(closure[anchor]).toEqual(await walkedByLookups(anchor, depth));
    }
  });

  it("keeps a recursive function in its own callers and answers unknown anchors with none", async () => {
    const loop = anchorOf("loop");
    const unknown = "0123456789abcdef" as AnchorId;
    const closure = await callerClosure(ctx.graph, [loop, unknown, anchorOf("alone")], 2);
    expect(named(closure[loop])).toEqual(["loop"]);
    expect(closure[unknown]).toEqual([]);
    expect(closure[anchorOf("alone")]).toEqual([]);
  });
});
