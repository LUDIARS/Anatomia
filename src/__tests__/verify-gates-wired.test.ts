/**
 * buildVerdict — coupling_delta / convention_drift の本番配線。
 *
 * 両ゲートは入力駆動 (thresholds / siblings が無ければ無条件 pass) で、
 * buildVerdict が両フィールドを渡していなかった間は CLI/MCP 経路で常に
 * no-op だった。ここでは analyze() した実コンテキストからの verify で
 * 両ゲートが実際に発火する (= 入力が配線されている) ことを固定する。
 */

import { describe, it, expect } from "vitest";
import { existsSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";
import { analyze, buildVerdict } from "../core.js";

const here = dirname(fileURLToPath(import.meta.url));
const FIXTURE = join(here, "fixtures", "mini");

describe("buildVerdict wires thresholds + siblings into the gates", () => {
  it("fires convention_drift and coupling_delta on a drifting hub function", async () => {
    expect(existsSync(FIXTURE)).toBe(true);
    const ctx = await analyze(FIXTURE, { quiet: true });

    // snake_case (siblings tick/emit/last are camel-family) + calls into every
    // existing function (coupling far above the tiny repo's p95, and absent
    // from the base graph so the delta semantics count it as an increase).
    const diff = [
      "int hub_spawn_everything(Runtime& rt, Skill& skill) {",
      "    Action a{1, 0.5f};",
      "    skill.add(a);",
      "    skill.replace(a);",
      "    int c = skill.count();",
      "    rt.tick(0.01f, skill);",
      "    rt.emit(a);",
      "    int l = rt.last();",
      "    return run_once(rt, skill) + c + l;",
      "}",
    ].join("\n");

    const verdict = await buildVerdict(ctx, diff, "runtime.cpp");
    expect(verdict.gates.length).toBe(5);

    const drift = verdict.gates.find((g) => g.gate === "convention_drift");
    expect(drift, "convention_drift gate missing").toBeDefined();
    expect(drift!.pass).toBe(false);
    expect(drift!.suggestion).toMatch(/hub_spawn_everything/);

    const coupling = verdict.gates.find((g) => g.gate === "coupling_delta");
    expect(coupling, "coupling_delta gate missing").toBeDefined();
    expect(coupling!.pass).toBe(false);
    expect(coupling!.suggestion).toMatch(/coupling/);

    // Both are WARN gates: the verdict itself still passes (no block failed).
    expect(verdict.pass).toBe(true);
  });

  it("stays quiet for a conforming small change", async () => {
    const ctx = await analyze(FIXTURE, { quiet: true });

    // camelCase-family name, single call: matches the local convention and
    // stays under the repo-relative coupling percentile.
    const diff = ["int peek(Runtime& rt) {", "    return rt.last();", "}"].join("\n");

    const verdict = await buildVerdict(ctx, diff, "runtime.cpp");
    const drift = verdict.gates.find((g) => g.gate === "convention_drift");
    const coupling = verdict.gates.find((g) => g.gate === "coupling_delta");
    expect(drift!.pass).toBe(true);
    expect(coupling!.pass).toBe(true);
  });

  it("attributes a single-file diff to its `+++ b/<path>` header, not \"<diff>\"", async () => {
    const ctx = await analyze(FIXTURE, { quiet: true });

    // A real unified diff for ONE file. The multi-file branch of buildVerdict
    // never runs here, so the path can only come from the diff header — while
    // it did not, every changed function was attributed to the literal
    // "<diff>", which no spec link, `by:path` rule or sibling sample matches.
    const body = [
      "int hub_spawn_everything(Runtime& rt, Skill& skill) {",
      "    Action a{1, 0.5f};",
      "    skill.add(a);",
      "    skill.replace(a);",
      "    int c = skill.count();",
      "    rt.tick(0.01f, skill);",
      "    rt.emit(a);",
      "    int l = rt.last();",
      "    return run_once(rt, skill) + c + l;",
      "}",
    ];
    const diff = [
      "diff --git a/runtime.cpp b/runtime.cpp",
      "--- a/runtime.cpp",
      "+++ b/runtime.cpp",
      `@@ -1,0 +1,${body.length} @@`,
      ...body.map((line) => `+${line}`),
    ].join("\n");

    const fromHeader = await buildVerdict(ctx, diff);
    const fromArgument = await buildVerdict(ctx, diff, "runtime.cpp");

    // Omitting targetPath must be equivalent to passing the header's path.
    expect(fromHeader.gates.map((g) => [g.gate, g.pass])).toEqual(
      fromArgument.gates.map((g) => [g.gate, g.pass]),
    );

    // convention_drift only gets a sibling sample once the path resolves: under
    // "<diff>" the sample was empty and the gate degenerated to a silent pass.
    const drift = fromHeader.gates.find((g) => g.gate === "convention_drift");
    expect(drift!.pass).toBe(false);
    expect(drift!.suggestion).toMatch(/hub_spawn_everything/);
  });
});

describe("buildVerdict over multiple files", () => {
  const runtime = [
    "diff --git a/runtime.cpp b/runtime.cpp",
    "--- a/runtime.cpp",
    "+++ b/runtime.cpp",
    "@@ -0,0 +1 @@",
    "+int read_totals(Runtime& r, Skill& s) { r.tick(1, s); return r.last() + s.count() + run_once(r, s); }",
  ].join("\n");
  const skill = [
    "diff --git a/skill.h b/skill.h",
    "--- a/skill.h",
    "+++ b/skill.h",
    "@@ -0,0 +1 @@",
    "+int readCount(Skill& s) { return s.count(); }",
  ].join("\n");

  it("preserves the individual warnings without failing the combined verdict", async () => {
    const ctx = await analyze(FIXTURE, { quiet: true });
    const first = await buildVerdict(ctx, runtime);
    const second = await buildVerdict(ctx, skill);
    expect(first.pass).toBe(true);
    expect(second.pass).toBe(true);
    expect(first.suggestion).toContain("[warn coupling_delta]");
    expect(first.suggestion).toContain("[warn convention_drift]");
    expect(second.suggestion).toContain("[warn spec_linkage]");

    const combined = await buildVerdict(ctx, [runtime, skill].join("\n"));
    const warnings = [...first.gates, ...second.gates].filter((g) => !g.pass);
    const merged = combined.gates.filter((g) => !g.pass);
    expect(merged).toHaveLength(warnings.length);
    expect(merged).toEqual(expect.arrayContaining(warnings));
    expect(combined.anchors).toEqual([...new Set([...first.anchors, ...second.anchors])].sort());
    expect(combined.suggestion).toContain(first.suggestion);
    expect(combined.suggestion).toContain(second.suggestion);
    expect(combined.pass).toBe(true);
  });

  it("rejects a forbidden call in either file position even alongside warnings", async () => {
    const ctx = await analyze(FIXTURE, { quiet: true });
    ctx.rules = [
      ...(ctx.rules ?? []),
      {
        id: "no-direct-count",
        scope: "global",
        description: "readCount must not call count",
        severity: "block",
        predicate: {
          type: "EdgeForbidden",
          from: { namePattern: "^readCount$" },
          to: { namePattern: "^count$" },
          kind: "calls",
        },
      },
    ];
    const blocked = await buildVerdict(ctx, skill);
    expect(blocked.pass).toBe(false);
    expect(blocked.suggestion).toContain("[BLOCK rule_conformance]");
    expect(blocked.suggestion).toContain("no-direct-count");
    for (const files of [[skill, runtime], [runtime, skill]]) {
      const combined = await buildVerdict(ctx, files.join("\n"));
      expect(combined.pass).toBe(false);
      expect(combined.suggestion).toContain(blocked.suggestion);
      expect(combined.suggestion).toContain("[warn convention_drift]");
    }
  });
});
