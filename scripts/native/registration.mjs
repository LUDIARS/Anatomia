#!/usr/bin/env node
// Bring praesidium.json and the native part of cc.acceptance.json in line with the tree.
//   node scripts/native/registration.mjs [--check] [--build-dir PATH]
// Needs a configured verify build, whose compile_commands.json is the source of the compile flags.
// praesidium.json is derived completely. An acceptance entry that exists is kept as it is, apart
// from tests that are gone. A new source gets the tests that include its header, or else the
// tests of its layer: narrow the entry by hand when one test is the relevant one.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { readFileSync, writeFileSync } from "node:fs";
import { dirname, join, posix, resolve } from "node:path";
import { parseArgs } from "node:util";

const root = resolve(import.meta.dirname, "../..");
const { values: { check, "build-dir": buildDir } } = parseArgs({ options: {
  check: { type: "boolean" }, "build-dir": { type: "string", default: "native/build/verify" },
} });
const read = path => readFileSync(join(root, path), "utf8");
const git = (...args) => execFileSync("git", ["-C", root, ...args], { encoding: "utf8", maxBuffer: 1 << 26 });
const tracked = new Set(git("ls-files", "-co", "--exclude-standard", "native").split("\n").filter(Boolean));
const slashes = path => path.replaceAll("\\", "/");

// Directories of pinned dependencies and the names under which the Praesidium host provides them.
const packages = [
  [/^lib\/lapilli\/native\/include$/, "lp-ddb3a35b0099"],
  [/\/_deps\/json-src\/include$/, "odeum-json-3-11-3"],
  [/\/(?:lorica-src|lorica)\/include$/, "lr-bf6e494bb709"],
  [/\/(?:celeritas-src|celeritas)\/include$/, "ce-551d539022b5"],
  [/\/(?:portus-src|portus)\/cpp\/include$/, "pt-81eae280bf59"],
  [/\/_deps\/quickjs-d7215b0ad3fc/, "quickjs-ng-d7215b0ad3fc"],
  [/\/_deps\/ts_runtime-src\/lib\/include$/, "tree-sitter-da6fe9beb4f7"],
  [/\/_deps\/boost-src$/, "odeum-boost-1-87-0"],
];

function units() {
  const commands = JSON.parse(read(join(buildDir, "compile_commands.json")));
  const list = [];
  for (const { file: absolute, command } of commands) {
    const file = slashes(absolute).replace(slashes(root) + "/", "");
    if (!tracked.has(file)) continue;
    // The executable receives an absolute root from CMake. Registration runs
    // from the checkout root, so record the same location relative to that root.
    const packageRootDefine = "-DANATOMIA_PACKAGE_ROOT=\\\"";
    const portableCommand = command.replaceAll(packageRootDefine + root + "\\\"", packageRootDefine + ".\\\"");
    const words = portableCommand.split(/\s+/);
    const packageRoot = words.find(word => word.startsWith("-DANATOMIA_PACKAGE_ROOT="));
    if (packageRoot) assert.equal(packageRoot, packageRootDefine + ".\\\"", file);
    const compilerSystemInclude = join(dirname(dirname(words[0])), "include");
    const includes = [], used = [];
    words.forEach((word, i) => {
      const path = word.startsWith("-I") ? word.slice(2) : word === "-isystem" ? words[i + 1] : null;
      if (!path || (word === "-isystem" && path === compilerSystemInclude)) return;
      const relative = slashes(path).replace(slashes(root) + "/", "");
      const dependency = packages.find(([pattern]) => pattern.test(relative));
      if (dependency) used.push(dependency[1]);
      else {
        assert.match(relative, /^native\//, `${file}: unknown include directory ${path}`);
        includes.push(relative);
      }
    });
    const defines = words.filter(word => word.startsWith("-D")).map(word => word.slice(2));
    const standard = words.find(word => word.startsWith("-std=")).slice(5);
    list.push({ file, standard, includes, defines, packages: used });
  }
  return list.sort((a, b) => (a.file < b.file ? -1 : 1));
}

const tests = [...tracked].filter(path => /^native\/tests\/.*test_[^/]*\.cpp$/.test(path));
const included = new Map(tests.map(test => [test, new Set(
  [...read(test).matchAll(/^#include "([^"]+)"/gm)].map(([, name]) =>
    name.startsWith(".") ? posix.normalize(posix.join(posix.dirname(test), name)) : "native/src/" + name),
)]));

function testsOf(source) {
  const header = source.replace(/\.[a-z]+$/, ".hpp");
  const direct = tests.filter(test => included.get(test).has(header));
  if (direct.length) return direct;
  // The nearest test directory which mirrors the source directory.
  for (let dir = posix.dirname(source); dir !== "native/src"; dir = posix.dirname(dir)) {
    const mirror = dir.replace("native/src", "native/tests") + "/";
    const near = tests.filter(test => test.startsWith(mirror));
    if (near.length) return near;
    const users = tests.filter(test => [...included.get(test)].some(name => name.startsWith(dir + "/")));
    if (users.length) return users;
  }
  throw new Error(`${source}: no test covers this directory`);
}

function acceptance() {
  const data = JSON.parse(read("cc.acceptance.json"));
  const kept = data.implementations.filter(entry => !entry.source.startsWith("native/") || tracked.has(entry.source));
  for (const entry of kept) {
    if (!entry.source.startsWith("native/src/")) continue;
    const present = entry.tests.filter(test => tracked.has(test));
    entry.tests = present.length ? present : testsOf(entry.source);
  }
  const known = new Set(kept.map(entry => entry.source));
  const added = [...tracked].filter(path => /^native\/src\/.*\.(cpp|hpp|c)$/.test(path) && !known.has(path)).sort();
  data.implementations = [...kept, ...added.map(source => ({ source, tests: testsOf(source) }))];
  return data;
}

let stale = 0;
for (const [path, value] of [["praesidium.json", { version: 1, native: units() }], ["cc.acceptance.json", acceptance()]]) {
  const text = JSON.stringify(value, null, 2) + "\n";
  const size = (value.native ?? value.implementations).length;
  if (read(path) === text) console.log(`${path}: ${size} entries, up to date`);
  else if (check) {
    ++stale;
    console.log(`${path}: out of date, ${size} entries expected`);
  } else {
    writeFileSync(join(root, path), text);
    console.log(`${path}: ${size} entries written`);
  }
}
process.exitCode = stale ? 1 : 0;
