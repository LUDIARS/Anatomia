import assert from "node:assert/strict";
import { readFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { capture, diff, isolated, replayed, root, save, task } from "./entry-fixture.mjs";

const symbols = ["checkout"];
const taskArgs = ["--task", task];
const valid = {
  verify: ["--diff", "-"], context: taskArgs, where: taskArgs,
  find: symbols, callers: symbols, callees: symbols,
  review: [], "spec-review": [], "domain-review": [], "pr-review": ["--base", "HEAD"],
  project: ["list"], "export-graph": ["--output", "../market.html"], web: ["--port", "0"],
  "cache-stats": ["--log", "../events.jsonl"], integral: ["--entry", "checkout"],
  domains: ["list"], trace: ["plan"], screens: [], scenes: [], entrypoints: [],
  knowledge: ["status", "--project", "market"], links: ["list"],
  plan: [...taskArgs, "--repo", ".", "--no-map", "--no-llm"],
  map: ["search", "checkout", "--repo", "."], "code-check": ["src/order.cpp"],
};
const invalid = {
  project: ["unknown"], "export-graph": ["--mode", "invalid"], web: ["--port", "-1"],
  "cache-stats": [], integral: [], domains: ["unknown"], trace: ["plan", "--lang", "invalid"],
  scenes: ["--max-depth", "0"], knowledge: ["unknown"], links: ["unknown"],
  plan: [], map: ["search"], "code-check": ["--fail-on", "invalid"],
};

async function sample(name, mode, args, compile) {
  return isolated(async box => {
    if (compile) box.env.NODE_COMPILE_CACHE = compile;
    const argv = [name, ...args];
    const stdin = name === "verify" && mode !== "invalid" ? diff : "";
    if (name === "cache-stats") {
      const events = [false, true].map(hit => JSON.stringify({
        kind: "get", ts: 1000, session: "market", ns: "card", hit, key: "a".repeat(64),
      }));
      writeFileSync(join(box.dir, "events.jsonl"), events.join("\n") + "\n");
    }
    const output = await capture(box, "bin/anatomia.mjs", argv, stdin);
    const responses = replayed(box.dir);
    // A clean fixture has no knowledge manifest, which requires a rebuild.
    const expected = mode === "invalid" || mode === "runtime-error"
      ? (name === "code-check" ? 2 : 1)
      : name === "knowledge" ? 1 : 0;
    assert.equal(output.exitCode, expected, JSON.stringify({ argv, output }).slice(0, 1024));
    if (name === "knowledge" && mode !== "invalid") assert.match(output.stdout, /manifest-missing/);
    if (mode === "json" && !["web", "export-graph"].includes(name)) JSON.parse(output.stdout);
    return { mode, argv, stdin, responses, ...output };
  }, name === "pr-review" ? "diff" : false);
}

export async function cli(dest, compile) {
  const source = readFileSync(join(root, "src/adapters/cli.ts"), "utf8");
  const names = [...source.matchAll(/(?:subcommand !== |argv\[0\] === )"([\w-]+)"/g)].map(m => m[1]);
  assert.deepEqual([...new Set(names)].sort(), Object.keys(valid).sort());
  assert.equal(Object.keys(valid).length, 25);
  const jobs = Object.entries(valid);
  async function worker() {
    while (jobs.length) {
      const [name, args] = jobs.shift();
      const cases = [
        await sample(name, "plain", args, compile),
        await sample(name, "json", [...args, "--json"], compile),
        await sample(name, "invalid", invalid[name] ?? ["--mode", "invalid"], compile),
      ];
      if (name === "domain-review") {
        cases.push(
          await sample(name, "plain", ["--by-layer"], compile),
          await sample(name, "json", ["--project", "market", "--by-layer", "--json"], compile),
          await sample(name, "runtime-error", ["--project", "missing"], compile),
          await sample(name, "runtime-error", ["--repo", "./absent"], compile),
          await sample(name, "runtime-error", ["--repo", "./absent/other"], compile),
          await sample(name, "runtime-error", ["--repo", "./absent", "--by-layer", "--json"], compile),
        );
        // Exercise the diagnostic's quoting and escaping with real Node output.
        for (const path of [
          "./mix'\"q", "./mix'\"q/child", "./both'\"`", "./both'\"${x}",
          "./A\u0001Q", "./A\u008BQ", "./A\tQ", "./single'", "./double\"",
          "./" + "x".repeat(100) + "\nnext\n",
        ]) {
          cases.push(await sample(name, "runtime-error", ["--repo", path], compile));
        }
      }
      save(join(dest, name + ".json"), cases);
    }
  }
  const done = await Promise.allSettled([worker(), worker(), worker()]);
  for (const row of done) if (row.status === "rejected") throw row.reason;
  save(join(dest, "unknown.json"), await sample("unknown", "invalid", [], compile));
}
