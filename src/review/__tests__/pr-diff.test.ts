import { execFileSync } from "node:child_process";
import { mkdtemp, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { afterEach, describe, expect, it } from "vitest";
import { analyze } from "../../core.js";
import { buildPrDiffReview, summarizeComplexity } from "../pr-diff.js";
import type { NodeMetrics } from "../../supply/metrics.js";
import type { AnchorId } from "../../types.js";

function metric(anchor: string, cyclomatic: number): NodeMetrics {
  return {
    anchor: anchor as AnchorId,
    cyclomatic,
    domainOverlap: 0,
    sharedStateFanIn: 0,
    crossDomainDepth: 0,
    fanIn: 0,
    fanOut: Math.max(0, cyclomatic - 1),
    coupling: Math.max(0, cyclomatic - 1),
  };
}

describe("summarizeComplexity", () => {
  it("returns a stable 0..100 score whose value falls as complexity rises", () => {
    expect(summarizeComplexity([])).toEqual({
      functions: 0,
      averageCyclomatic: 0,
      maximumCyclomatic: 0,
      score: 100,
    });
    const simple = summarizeComplexity([metric("a", 1), metric("b", 1)]);
    const complex = summarizeComplexity([metric("a", 5), metric("b", 5)]);
    expect(simple.score).toBe(100);
    expect(complex.score).toBe(50);
    expect(complex.averageCyclomatic).toBe(5);
    expect(complex.maximumCyclomatic).toBe(5);
  });
});

describe("buildPrDiffReview caller impact", () => {
  const roots: string[] = [];
  afterEach(async () => {
    await Promise.all(roots.splice(0).map((root) => rm(root, { recursive: true, force: true })));
  });

  it("reports callers of changed functions only when a depth is requested", async () => {
    const root = await mkdtemp(join(tmpdir(), "anatomia-pr-impact-"));
    roots.push(root);
    const git = (...args: string[]) => execFileSync(
      "git", ["-c", "user.name=t", "-c", "user.email=t@example.invalid", ...args], { cwd: root, stdio: "pipe" });
    const source = (value: string) => [
      `export function base(): number { return ${value}; }`,
      "export function middle(): number { return base() + 1; }",
      "export function top(): number { return middle() + 2; }",
      "",
    ].join("\n");
    git("init", "-q", "-b", "main");
    await writeFile(join(root, "a.ts"), source("1"));
    git("add", ".");
    git("commit", "-q", "-m", "one");
    await writeFile(join(root, "a.ts"), source("Math.max(1, Math.min(2, 3))"));

    const ctx = await analyze(root, {});
    const anchorOf = (name: string) => ctx.functions.find((fn) => fn.name === name)!.id!;

    const plain = await buildPrDiffReview(ctx, { base: "main" });
    expect(plain.diff.anchors.changed).toEqual([anchorOf("base")]);
    expect("impact" in plain).toBe(false);

    const review = await buildPrDiffReview(ctx, { base: "main", callerDepth: 2 });
    expect(review.impact).toEqual({
      callerDepth: 2,
      callers: { [anchorOf("base")]: [anchorOf("middle"), anchorOf("top")].sort() },
    });
  });
});
