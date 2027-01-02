/**
 * T31 — CLI adapter tests.
 *
 * Tests parseArgs and the pure runCli logic.
 * Uses a temp directory with one .cpp file for integration-style verify tests.
 */

import { describe, it, expect, beforeAll, afterAll } from "vitest";
import { mkdir, mkdtemp, writeFile, rm } from "node:fs/promises";
import { join } from "node:path";
import { tmpdir } from "node:os";
import { parseArgs, runCli, diffTargetPaths } from "../cli.js";
import type { CliArgs } from "../cli.js";
import { PLAN_VERSION, planFilePath, savePlan, type Plan } from "../../supply/plan/index.js";

// ---------------------------------------------------------------------------
// parseArgs
// ---------------------------------------------------------------------------

describe("parseArgs", () => {
  it("parses verify subcommand with --repo and --diff", () => {
    const args = parseArgs(["verify", "--repo", "/my/repo", "--diff", "patch.diff"]);
    expect(args.subcommand).toBe("verify");
    expect(args.repoPath).toBe("/my/repo");
    expect(args.diff).toBe("patch.diff");
  });

  it("parses context subcommand with --task", () => {
    const args = parseArgs(["context", "--repo", "/r", "--task", "add skill"]);
    expect(args.subcommand).toBe("context");
    expect(args.task).toBe("add skill");
  });

  it("parses where subcommand with --json flag", () => {
    const args = parseArgs(["where", "--repo", "/r", "--task", "dodge", "--json"]);
    expect(args.subcommand).toBe("where");
    expect(args.json).toBe(true);
  });

  it("parses symbol lookup subcommands", () => {
    const args = parseArgs(["find", "hello", "--repo", "/r", "--mode", "substring", "--limit", "3", "--json"]);
    expect(args.subcommand).toBe("find");
    expect(args.symbol).toBe("hello");
    expect(args.mode).toBe("substring");
    expect(args.limit).toBe(3);
    expect(args.json).toBe(true);
    expect(parseArgs(["callers", "hello", "--repo", "/r"]).symbol).toBe("hello");
    expect(parseArgs(["callees", "hello", "--repo", "/r"]).symbol).toBe("hello");
  });

  it("parses short flags -r -d -t -j", () => {
    const args = parseArgs(["verify", "-r", "/x", "-d", "-", "-j"]);
    expect(args.repoPath).toBe("/x");
    expect(args.diff).toBe("-");
    expect(args.json).toBe(true);
  });

  it("throws on unknown subcommand", () => {
    expect(() => parseArgs(["unknown", "--repo", "/r"])).toThrow();
  });

  it("parses domains suggest", () => {
    const args = parseArgs(["domains", "suggest", "--repo", "/r", "--no-llm", "--json"]);
    expect(args.subcommand).toBe("domains");
    expect(args.domainsAction).toBe("suggest");
    expect(args.noLlm).toBe(true);
    expect(args.json).toBe(true);
  });

  it("parses knowledge actions and rejects ambiguous options", () => {
    expect(parseArgs(["knowledge", "status", "--project", "fixture", "--json"]))
      .toMatchObject({ subcommand: "knowledge", knowledgeAction: "status", project: "fixture", json: true });
    expect(parseArgs(["knowledge", "migration-plan", "-p", "fixture"]).knowledgeAction).toBe("migration-plan");
    expect(() => parseArgs(["knowledge", "status", "--project"])).toThrow(/requires an id/);
    expect(() => parseArgs(["knowledge", "status", "--unknown"])).toThrow(/Unknown knowledge option/);
  });

  it("parses spec-review", () => {
    const args = parseArgs(["spec-review", "--repo", "/r", "--json"]);
    expect(args.subcommand).toBe("spec-review");
    expect(args.repoPath).toBe("/r");
    expect(args.json).toBe(true);
  });

  it("parses ephemeral pr-review with an explicit base", () => {
    const args = parseArgs(["pr-review", "--repo", "/r", "--base", "origin/develop", "--json"]);
    expect(args.subcommand).toBe("pr-review");
    expect(args.repoPath).toBe("/r");
    expect(args.base).toBe("origin/develop");
    expect(args.json).toBe(true);
  });

  it("opts into enforcing the dual-layer domain gate only when requested", () => {
    expect(parseArgs(["pr-review", "--repo", "/r"]).enforceDualLayerDomainGate).toBe(false);
    expect(parseArgs(["pr-review", "--repo", "/r", "--enforce-dual-layer-domain-gate"]).enforceDualLayerDomainGate).toBe(true);
  });

  it("reads --caller-depth for pr-review and rejects anything but a non-negative integer", () => {
    expect(parseArgs(["pr-review", "--repo", "/r"]).callerDepth).toBeUndefined();
    expect(parseArgs(["pr-review", "--repo", "/r", "--caller-depth", "2"]).callerDepth).toBe(2);
    expect(parseArgs(["pr-review", "--caller-depth", "0"]).callerDepth).toBe(0);
    for (const bad of ["-1", "1.5", "x"]) {
      expect(() => parseArgs(["pr-review", "--caller-depth", bad])).toThrow(/non-negative integer/);
    }
    expect(() => parseArgs(["pr-review", "--caller-depth"])).toThrow(/non-negative integer/);
  });

  it("defaults repoPath to cwd when --repo is absent", () => {
    const args = parseArgs(["context"]);
    expect(args.repoPath).toBe(process.cwd());
  });

  it("parses map and plan map-selection options", () => {
    expect(parseArgs(["map", "search", "切り絵のデモ", "--limit", "4", "--project", "pictor"]))
      .toMatchObject({
        subcommand: "map",
        mapAction: "search",
        query: "切り絵のデモ",
        limit: 4,
        projects: ["pictor"],
      });
    expect(parseArgs(["plan", "--task", "x", "--no-map"]))
      .toMatchObject({ subcommand: "plan", hintsFromMap: false });
    expect(() => parseArgs(["map", "search", "x", "--limit", "0.5"]))
      .toThrow(/positive integer/);
    expect(() => parseArgs(["map", "show", "p", "--repo"]))
      .toThrow(/requires a path/);
  });

  it("parses prepared domain navigation and rejects invalid pagination", () => {
    expect(parseArgs(["map", "domains", "--project", "pictor"]))
      .toMatchObject({ mapAction: "domains", project: "pictor" });
    expect(parseArgs(["map", "functions", "business:orders", "--project", "pictor", "--layer", "business", "--name", "place", "--offset", "20", "--limit", "10"]))
      .toMatchObject({ mapAction: "functions", query: "business:orders", layer: "business", name: "place", offset: 20, limit: 10 });
    expect(parseArgs(["map", "function", "anchor-1", "--project", "pictor"]))
      .toMatchObject({ mapAction: "function", query: "anchor-1" });
    expect(() => parseArgs(["map", "functions", "business:orders", "--offset", "-1"]))
      .toThrow(/nonnegative/);
    expect(() => parseArgs(["map", "functions", "business:orders", "--layer", "unknown"]))
      .toThrow(/business or program/);
  });

  it("parses verify --file / -f (changed path for by:path rules)", () => {
    expect(parseArgs(["verify", "-d", "-", "--file", "src/scene/x.cpp"]).file).toBe("src/scene/x.cpp");
    expect(parseArgs(["verify", "-d", "-", "-f", "src/gpu/y.cpp"]).file).toBe("src/gpu/y.cpp");
    expect(parseArgs(["verify", "-d", "-"]).file).toBeUndefined();
  });
});

describe("diffTargetPaths", () => {
  it("extracts changed file paths from +++ b/ headers (strips b/, dedups, in order)", () => {
    const diff = [
      "diff --git a/src/scene/s.cpp b/src/scene/s.cpp",
      "--- a/src/scene/s.cpp",
      "+++ b/src/scene/s.cpp",
      "@@ -1 +1,2 @@",
      "+void f() {}",
      "--- a/src/gpu/g.cpp",
      "+++ b/src/gpu/g.cpp",
      "@@ -1 +1,2 @@",
      "+void h() {}",
    ].join("\n");
    expect(diffTargetPaths(diff)).toEqual(["src/scene/s.cpp", "src/gpu/g.cpp"]);
  });

  it("handles new files and uses the pre-image path for deletions", () => {
    const diff = [
      "--- /dev/null",
      "+++ b/src/scene/new.cpp",
      "@@ -0,0 +1,2 @@",
      "+void g() {}",
      "--- a/src/scene/removed.cpp",
      "+++ /dev/null",
      "@@ -1,1 +0,0 @@",
      "-void old() {}",
    ].join("\n");
    expect(diffTargetPaths(diff)).toEqual(["src/scene/new.cpp", "src/scene/removed.cpp"]);
  });
});

// ---------------------------------------------------------------------------
// runCli — integration tests with a real temp dir
// ---------------------------------------------------------------------------

let tmpDir: string;
const SIMPLE_CPP = "void hello() { }\nvoid world() { hello(); }\n";

beforeAll(async () => {
  tmpDir = await mkdtemp(join(tmpdir(), "anatomia-cli-test-"));
  await writeFile(join(tmpDir, "main.cpp"), SIMPLE_CPP, "utf8");
  await mkdir(join(tmpDir, "spec"), { recursive: true });
  await writeFile(
    join(tmpDir, "spec", "Mini.md"),
    "# Combat\n\nDamage is dealt on hit.\n\n# Movement\n\nActors move at speed.\n",
    "utf8",
  );
});

afterAll(async () => {
  await rm(tmpDir, { recursive: true, force: true });
});

describe("runCli verify", () => {
  it("exits 0 and returns JSON for clean diff", async () => {
    const args: CliArgs = {
      subcommand: "verify",
      repoPath: tmpDir,
      diff: join(tmpDir, "main.cpp"),
      json: true,
    };
    const { exitCode, output } = await runCli(args);
    expect(exitCode).toBe(0);
    const parsed = JSON.parse(output);
    expect(parsed).toHaveProperty("pass", true);
    expect(Array.isArray(parsed.gates)).toBe(true);
  });

  it("outputs human summary when --json is not set", async () => {
    const args: CliArgs = {
      subcommand: "verify",
      repoPath: tmpDir,
      diff: join(tmpDir, "main.cpp"),
      json: false,
    };
    const { exitCode, output } = await runCli(args);
    expect(exitCode).toBe(0);
    expect(output).toMatch(/PASS/);
  });

  it("accepts a unified diff and verifies the post-image hunk", async () => {
    const diffPath = join(tmpDir, "change.diff");
    await writeFile(
      diffPath,
      [
        "diff --git a/main.cpp b/main.cpp",
        "index 1111111..2222222 100644",
        "--- a/main.cpp",
        "+++ b/main.cpp",
        "@@ -1,2 +1,6 @@",
        " void hello() { }",
        " void world() { hello(); }",
        "+void addedFromDiff() {",
        "+  hello();",
        "+}",
        "",
      ].join("\n"),
      "utf8",
    );

    const args: CliArgs = {
      subcommand: "verify",
      repoPath: tmpDir,
      diff: diffPath,
      json: true,
    };
    const { output } = await runCli(args);
    const parsed = JSON.parse(output);
    const specGate = parsed.gates.find((g: { gate: string }) => g.gate === "spec_linkage");

    expect(specGate.pass).toBe(false);
    expect(specGate.suggestion).toContain("addedFromDiff");
  });

  it("uses the current repo's slice of a persisted cross-repo plan", async () => {
    const diffPath = join(tmpDir, "cross-plan.diff");
    await writeFile(
      diffPath,
      [
        "diff --git a/main.cpp b/main.cpp",
        "--- a/main.cpp",
        "+++ b/main.cpp",
        "@@ -1 +1 @@",
        "-void hello() { }",
        "+void hello() { world(); }",
      ].join("\n"),
      "utf8",
    );
    const item = (repo: string, plannedPaths: string[]) => ({
      id: `${repo}/example`,
      dependsOn: [],
      uxCritical: false,
      repo,
      domain: "example",
      status: "existing" as const,
      responsibility: "example",
      plannedPaths,
      ownedPathPatterns: [],
      neededTypes: [],
      layer: "src",
      dataDefs: [],
      duplicates: [],
      exemplar: null,
    });
    const crossPlan: Plan = {
      version: PLAN_VERSION,
      task: "cross repo",
      taskHash: "abcdefabcdefabcd",
      generatedAt: "2026-09-05T00:00:00.000Z",
      repos: ["repo-a", "repo-b"],
      source: "deterministic",
      items: [item("repo-a", ["other.cpp"]), item("repo-b", ["main.cpp"])],
      unresolved: [],
      questions: [],
      notes: [],
      layerWarnings: [],
    };
    await savePlan(crossPlan, [{ id: "repo-a", repoPath: tmpDir }]);

    const { output } = await runCli({
      subcommand: "verify",
      repoPath: tmpDir,
      diff: diffPath,
      planPath: planFilePath(tmpDir, crossPlan.taskHash),
      json: true,
    });
    const parsed = JSON.parse(output);
    const gate = parsed.gates.find((g: { gate: string }) => g.gate === "plan_conformance");
    expect(gate.pass).toBe(false);
    expect(gate.suggestion).toContain("main.cpp");
  });
});

describe("runCli context", () => {
  it("returns JSON ContextBundle and exits 0", async () => {
    const args: CliArgs = {
      subcommand: "context",
      repoPath: tmpDir,
      task: "add a skill domain",
    };
    const { exitCode, output } = await runCli(args);
    expect(exitCode).toBe(0);
    const parsed = JSON.parse(output);
    expect(parsed).toHaveProperty("applicableRules");
    expect(parsed).toHaveProperty("exemplars");
  });
});

describe("runCli where", () => {
  it("returns landings JSON and exits 0", async () => {
    const args: CliArgs = {
      subcommand: "where",
      repoPath: tmpDir,
      task: "add movement",
    };
    const { exitCode, output } = await runCli(args);
    expect(exitCode).toBe(0);
    const parsed = JSON.parse(output);
    expect(parsed).toHaveProperty("landings");
    expect(Array.isArray(parsed.landings)).toBe(true);
  });
});

describe("runCli symbol lookup", () => {
  it("finds symbols as JSON", async () => {
    const { exitCode, output } = await runCli({
      subcommand: "find",
      repoPath: tmpDir,
      symbol: "hello",
      json: true,
    });
    expect(exitCode).toBe(0);
    const parsed = JSON.parse(output);
    expect(parsed.hits[0].name).toBe("hello");
  });

  it("lists callers in human output", async () => {
    const { output } = await runCli({
      subcommand: "callers",
      repoPath: tmpDir,
      symbol: "hello",
      json: false,
    });
    expect(output).toContain("world");
    expect(output).toContain("fanIn=");
  });
});

describe("runCli domains suggest", () => {
  it("returns read-only domain suggestions without writing editable defs", async () => {
    const args: CliArgs = {
      subcommand: "domains",
      repoPath: tmpDir,
      domainsAction: "suggest",
      noLlm: true,
      json: true,
    };
    const { exitCode, output } = await runCli(args);
    expect(exitCode).toBe(0);
    const parsed = JSON.parse(output);
    expect(parsed.drafts.map((d: { name: string }) => d.name).sort()).toEqual(["Combat", "Movement"]);
  });
});

describe("runCli spec-review", () => {
  it("runs the AIFormat-backed spec review without source analysis", async () => {
    const args: CliArgs = {
      subcommand: "spec-review",
      repoPath: tmpDir,
      json: true,
    };
    const { exitCode, output } = await runCli(args);
    expect(exitCode).toBe(0);
    const parsed = JSON.parse(output);
    expect(parsed.criteria.name).toBe("AIFormat");
    expect(parsed.findings.map((f: { kind: string }) => f.kind)).toContain("STRAY_FILE");
  });
});
