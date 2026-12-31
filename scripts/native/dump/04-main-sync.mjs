// Node 22 reference for the guards which main added after the port began: Markdown line readers,
// the syntax depth limit, and the liveness route.
import assert from "node:assert/strict";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";

const args = process.argv.slice(2);
const check = args[0] === "--check";
assert.deepEqual(args, check ? ["--check"] : []);
assert.equal(process.versions.node.split(".")[0], "22");
const output = resolve(import.meta.dirname, "../../../native/tests/golden/04");
const temp = mkdtempSync(join(tmpdir(), "anatomia-main-sync-"));
for (const key of Object.keys(process.env)) {
  if (/^(ANATOMIA_|EXCUBITOR_)/.test(key)) delete process.env[key];
}
Object.assign(process.env, { HOME: temp, ANATOMIA_VESTIGIUM: "0", ANATOMIA_WEB_TOKEN: "fixture" });

const { definitionLine, headingLine, keyValueLine, textAfterSpace } = await import("../../../dist/knowledge/markdown-line.js");
const { parseOkfContent } = await import("../../../dist/knowledge/okf-parser.js");
const { MAX_SYNTAX_DEPTH, parse, SyntaxTooDeepError } = await import("../../../dist/dag/parser.js");
const { runCodeChecks } = await import("../../../dist/code-checks/run.js");
const { analyze } = await import("../../../dist/core.js");
const { createApp } = await import("../../../dist/adapters/web/server.js");

// JSON has no undefined, so a null result stays distinct from an empty string.
function markdown() {
  const spaces = ["", " ", "  ", "\t", "\u3000", "\u00a0 ", "\ufeff\t", " \u2028", "\u2028 ", " \r", "\r ", "\u0085", "\u180e "];
  const texts = ["", "a", "語 😀", "a  b", "a\rb", "a\u2028b", "a\u2029", "a\r", "a \u0085", "#", "*x*"];
  const rests = spaces.flatMap(space => texts.map(text => space + text)).concat("a", "a b  ", " a  ", "\u3000😀\u3000");
  const marks = ["", "#", "##", "###", "######", "#######", " #"];
  const definitions = [
    ...["a", "a ", " a ", "", " ", "  ", "語 ", "\u3000", "\u3000\u3000", "😀", "😀 ", "a\r", "a\u2028 "]
      .flatMap(term => [":", "::", ":::"].flatMap(colon => ["", " ", "  ", "x", " x", " x : y ", " \r", "\r ", "  \u2028", " x\r", " x\ry", "\u3000x\u3000"]
        .map(text => term + colon + text))),
    "x".repeat(120) + " : a", "x".repeat(121) + " : a", "語".repeat(120) + " : a", "😀".repeat(60) + " : a",
    "😀".repeat(61) + " : a", " ".repeat(200) + "x : a", "no colon", "http://example : x",
  ];
  const pairs = ["", ":", "a", "a:", "a: ", "a:b", "a : b", "a::b", "語 :  値", ": b", " : b", "a:\rb", "a:b\r", "a:\r", "a:b\u2029c", "a\u2028b: c", "a: b: c"];
  const lines = marks.flatMap(mark => rests.map(rest => mark + rest));
  return {
    textAfterSpace: rests.map(input => [input, textAfterSpace(input)]),
    headingLine: lines.map(input => [input, headingLine(input, 1), headingLine(input, 3), headingLine(input, 6)]),
    definitionLine: definitions.map(input => [input, definitionLine(input)]),
    keyValueLine: pairs.map(input => [input, keyValueLine(input)]),
  };
}

function documents() {
  const nested = depth => "[".repeat(depth) + "x" + "]".repeat(depth);
  const sources = {
    lists: ["---", "type: feature", `edge: ${nested(64)}`, `deep: ${nested(65)}`, `deeper: ${nested(70)}`,
      `comma: ${"[".repeat(66)}a, "b", null, 1.50, [c]${"]".repeat(66)}`, "empty: []", "blank: [ , '']", "single: [[true]]",
      "open: [", "items:", "  -  a ", "  - [x, 2]", "  -b: c", "  - ", "  -\u3000語", "---", "text"].join("\n"),
    fields: ["---", "a:b", " : no key", "colon only:", "  nested: 1", "  deeper:", "    leaf: 'x'", "  back: false",
      "time: 10:20", "line: a\u2028b", "after: ok", "語 : 値", "---", "", "body"].join("\n"),
    labels: ["# [id: one] Title", "# [ID:two]Title", "# [id: ] Blank", "# [id:]Not", "# Title {#three}", "# Title{#four} ", "# {#five}",
      "# Title {#six} x", "# A {#x} {#seven}", "# A {#bad id}", "# A {#}", "# A }", "#  ", "# \u3000", "####### seven", "#no space",
      "- [id: item] listed {#ignored}", "- plain {#listed}", "text {#paragraph}"].join("\n\n"),
    definitions: ["term : text", "term :: text", "term ::: text", "term: text", " a : b : c ", "語 : 値 {#id}", "a :  ", "x : ", ` ${"y".repeat(120)} : max`,
      `${"y".repeat(121)} : long`, "\u3000: none", "\u3000\u3000: blank term"].join("\n\n"),
    tables: ["| a | b |", " |:-:| -- |  ", "| 1 | 2 |", "", "| a | b |", "| - | x |", "", "|a|", "---|", "|1|2|", "", "|a|", "|", "|b|"].join("\n"),
  };
  return Object.entries(sources).map(([name, source]) => [name, source, parseOkfContent(source, name + ".md")]);
}

// The deepest accepted nesting per grammar. Doubling and bisection keep the search short.
const shapes = {
  cpp: ["int f(){return ", "(", "1", ")", ";}"],
  c_sharp: ["class A{int F(){return ", "(", "1", ")", ";}}"],
  typescript: ["function f(){return ", "[", "1", "]", "}"],
  tsx: ["const v = ", "<b>", "x", "</b>", ";"],
};
const nest = (lang, count) => {
  const [before, open, inner, close, after] = shapes[lang];
  return before + open.repeat(count) + inner + close.repeat(count) + after;
};
async function accepted(source, lang) {
  try {
    (await parse(source, lang)).delete();
    return null;
  } catch (error) {
    assert.ok(error instanceof SyntaxTooDeepError);
    return error.message;
  }
}
async function depth() {
  const limits = [];
  for (const [lang, shape] of Object.entries(shapes)) {
    let low = 1, high = 2 * MAX_SYNTAX_DEPTH;
    while (high - low > 1) {
      const middle = (low + high) >> 1;
      if (await accepted(nest(lang, middle), lang) === null) low = middle;
      else high = middle;
    }
    limits.push({ lang, shape, accepted: low, message: await accepted(nest(lang, high), lang) });
  }
  const deep = nest("cpp", 1000);
  const report = await runCodeChecks([
    { file: "deep.cpp", text: deep }, { file: "broken.cpp", text: "int f( {" }, { file: "plain.cpp", text: "int* p = new int;\n" },
  ]);
  const repo = join(temp, "repo");
  mkdirSync(repo);
  writeFileSync(join(repo, "deep.cpp"), deep);
  writeFileSync(join(repo, "plain.cpp"), "int plain(){return 1;}\n");
  const context = await analyze(repo, { quiet: true });
  return {
    max: MAX_SYNTAX_DEPTH, limits, deep,
    checks: { files: report.files, parseErrors: report.parseErrors, rules: report.findings.map(f => [f.file, f.rule]) },
    analysis: {
      skipped: context.skipped.map(({ reason }) => reason),
      functions: context.files.flatMap(file => file.functions.map(fn => fn.name)),
    },
  };
}

async function health() {
  const responses = [];
  for (const version of [null, "", " \t", " 1.2.3\n", "語-1 \"q\""]) {
    if (version === null) delete process.env.EXCUBITOR_SERVICE_VERSION;
    else process.env.EXCUBITOR_SERVICE_VERSION = version;
    const app = createApp({ repoPath: temp, files: [], domains: [] });
    // Mounted once, so a later change of the variable must not show.
    process.env.EXCUBITOR_SERVICE_VERSION = "later";
    for (const [method, path] of [["GET", "/api/health"], ["HEAD", "/api/health"], ["GET", "/api/%68ealth?x=1"], ["GET", "/api/health/"], ["POST", "/api/health"]]) {
      const response = await app.request(path, { method });
      responses.push({ version, method, path, status: response.status, type: response.headers.get("content-type"), body: await response.text() });
    }
  }
  return responses;
}

try {
  const data = { markdown: markdown(), documents: documents(), depth: await depth(), health: await health() };
  const bytes = JSON.stringify(data, null, 1) + "\n";
  const path = join(output, "main-sync.json");
  if (check) assert.equal(readFileSync(path, "utf8"), bytes);
  else {
    mkdirSync(output, { recursive: true });
    writeFileSync(path, bytes);
  }
  console.log("main-sync.json", bytes.length);
} finally {
  rmSync(temp, { recursive: true, force: true });
}
