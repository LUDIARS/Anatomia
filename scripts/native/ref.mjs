// Stage only generators and inputs. Some suites read preceding outputs (e.g.
// git -> MCP). They must see fresh Node bytes even in --check or on first use.
import assert from "node:assert/strict";
import { execFile } from "node:child_process";
import { copyFileSync, cpSync, mkdirSync, readdirSync, symlinkSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { promisify } from "node:util";
import { gitRoots } from "./ref-git.mjs";

const run = promisify(execFile);
export const refDirs = ["ref-dag", "ref-cache", "ref-knowledge", "ref-mcp"];

// Let all children finish before removing their working directories.
async function together(jobs) {
  const results = await Promise.allSettled(jobs);
  const errors = results.filter(r => r.status === "rejected").map(r => r.reason);
  if (errors.length) throw new AggregateError(errors, "Node reference generation failed");
}

export async function references(root, scratch, env) {
  const tests = join(scratch, "native/tests");
  for (const name of ["bin", "dist", "node_modules", "spec", "src", "lib"]) {
    symlinkSync(join(root, name), join(scratch, name), "dir");
  }
  // Dumpers resolve files relative to import.meta.url. The graph, log and metrics dumpers read
  // the fresh market and recovery contexts already produced by analysis().
  for (const input of ["native/fuzz", "native/tests/fixtures", "runtime"]) {
    cpSync(join(root, input), join(scratch, input), { recursive: true });
  }
  mkdirSync(join(scratch, "scripts/native/dump"), { recursive: true });
  // The entry-* helpers run a command in a project of its own.
  for (const name of ["analysis.mjs", "entry-fixture.mjs", "entry-replay.mjs"]) {
    copyFileSync(join(root, "scripts/native", name), join(scratch, "scripts/native", name));
  }
  // Every numbered dumper takes part, in name order. Adding one needs no edit here.
  const dumpers = readdirSync(join(root, "scripts/native/dump")).filter(name => /^\d\d-.*\.mjs$/.test(name)).sort();
  // 08-derive replays the transactions which 08-log has just written.
  dumpers.sort((a, b) => Number(b === "08-log.mjs") - Number(a === "08-log.mjs"));
  for (const name of dumpers) {
    const dump = join("scripts/native/dump", name);
    const staged = join(scratch, dump);
    copyFileSync(join(root, dump), staged);
    await run(process.execPath, [staged], { cwd: scratch, env });
  }
  for (const name of refDirs) {
    const dir = join(root, "native/tests", name);
    mkdirSync(join(tests, name), { recursive: true });
    for (const file of readdirSync(dir)) {
      if (/\.(data|mjs)$/.test(file)) copyFileSync(join(dir, file), join(tests, name, file));
    }
  }

  const suite = name => {
    const dir = join(tests, "ref-" + name);
    const capture = async (script, ...args) => {
      const { stdout } = await run(process.execPath, [join(dir, script + ".mjs"), ...args], {
        cwd: root, env, maxBuffer: 8 * 1024 * 1024,
      });
      assert.ok(stdout.length, "no output from " + script);
      return stdout;
    };
    const save = (name, data) => writeFileSync(join(dir, name), data, { flag: "wx" });
    const emit = async (file, script, ...args) => save(file, await capture(script, ...args));
    return { dir, capture, save, emit };
  };

  async function dag() {
    const { emit, capture, save } = suite("dag");
    await emit("merkle.golden", "golden", "--emit");
    await emit("unit.golden", "unit", "--emit");
    for (const name of ["normalize", "signature"]) {
      await emit(name + ".golden", name, "--emit");
      await emit(name + ".sources", name, "--sources");
    }
    const repos = JSON.parse(await capture("repo", "--emit"));
    for (const name of ["repo", "subset", "changed"]) save(name + ".golden", repos[name]);
    await emit("git.golden", "git", ...gitRoots(scratch, env), "print");
    await emit("typescript.golden", "typescript", "--print");
    for (const name of ["methods", "nested", "heritage", "tsx"]) {
      await emit(name + ".golden", "methods", "--print", "--" + name);
    }
    // Each promoted syntax case is checked against its original recovery set.
    for (const group of [
      ["parameters", "imports", "attributes", "branches"],
      ["aliases", "arrays", "strings", "compounds"],
      ["objects", "constraints", "throws", "records"],
      ["defaults", "rests", "templates", "values"],
      ["loops", "literals", "members", "regexes"],
      ["constructors", "flow"],
    ]) await together(group.map(name => emit(name + ".golden", "imports", "--print", "--" + name)));
  }

  async function cache() {
    const { emit, dir } = suite("cache");
    for (const name of ["card", "verify", "target", "cosine", "domains", "membership", "multi", "subtree", "all"]) {
      await emit(name + ".golden", name + "-fixture", "--print");
    }
    await emit("hunks.golden", "hunks-fixture", "--print");
    await emit("delta.golden", "hunks-fixture", "--print", "delta");
    await emit("mixed.golden", "hunks-fixture", "--print", "mixed", join(dir, "mixed.invalid"));
    await emit("stats.golden", "stats", join(scratch, "stats"), "--print", join(dir, "stats.inputs"));
  }

  async function knowledge() {
    const { emit } = suite("knowledge");
    await emit("scenes.inc", "scene-fixture", "--print");
    for (const name of ["chain", "replay", "revision"]) await emit(name + ".inc", name + "-fixture", "--print");
    for (const name of ["annotations", "plan", "mcp"]) await emit(name + ".golden", name + "-fixture", "--print");
    await emit("status.golden", "mcp-fixture", "--print-status");
    await emit("missing.golden", "recovery-fixture", "--print-missing");
    await emit("stale.golden", "stale-fixture", "--print-stale");
    for (const name of ["plan", "knowledge", "scenes", "code"]) {
      await emit(name + "-cli.golden", name + "-cli", "--print");
    }
  }

  async function direct() {
    const { emit, dir } = suite("knowledge");
    for (const name of ["direct", "named", "files", "lines", "unicode"]) {
      const flags = name === "direct" ? [] : [name === "named" ? "--names" : "--" + name];
      await emit(name + "-cli.golden", "direct-cli", "--print", join(dir, name + ".inc"), ...flags);
    }
  }

  async function mcp() {
    const { emit } = suite("mcp");
    for (const name of ["analyze", "find", "graph", "projects", "roots", "snapshots"]) {
      await emit(name + ".golden", name, "--print");
    }
    await emit("switch.golden", "roots", "--print-switch");
    for (const name of ["map_anchor", "map_domains", "map_functions"]) {
      await emit(name + ".golden", name, join(scratch, name), "--print");
    }
    for (const name of ["symbols", "project_cli", "reacquire", "trees", "approved"]) {
      await emit(name + ".golden", "registered", name);
    }
  }

  await suite("cache").emit("git.golden", "git-fixture", "--print");
  await together([dag(), cache(), knowledge(), direct(), mcp()]);
}
