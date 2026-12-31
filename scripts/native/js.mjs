import assert from "node:assert/strict";
import { mkdirSync, readFileSync, readdirSync, writeFileSync } from "node:fs";
import { join, posix, win32 } from "node:path";
import ts from "typescript";
import { examples } from "./regex-inputs.mjs";

const boundary = [
  "", "a", "A", "z", "Z", "a_1", "1", "10", "2", "-0", "\0", " \t\r\n", "\n", "\r", "\r\n",
  "\uFEFF", "\u00a0", "\u3000", "\u2028", "\u2029", "\u0085", "\u180e", "\u200b", "\u200d",
  "é", "e\u0301", "Å", "Å", "ß", "ẞ", "İ", "ı", "ΟΣ", "ΟΣΑ", "Σ", "ς", "Ｋ", "K", "ﬃ",
  "カ", "が", "か\u3099", "ｶﾞ", "ガ", "日本語", "東京", "大阪", "領収書", "値🧾", "😀", "𠮷", "\uE000",
  "A😀B", "x\nx", "A.B", "a-b", "💡.ts", "prefix / src\\file.cpp:42", "CamelCase42",
  "## 仕様\n\n本文", "foo::bar()", "/api/projects/:id/summary", "diff --git a/x b/x\n@@ -1 +1 @@\n-old\n+new",
  "--- a/code.cpp", "+++ b/code.cpp", "export function main() {}", "src/adapters/cli.ts", "0123456789abcdef",
];

// Parse TypeScript rather than scanning slash-delimited text: division, strings
// and comments can all contain things that look like regular expressions.
function inventory() {
  const patterns = new Map();
  const samples = new Set([...boundary, ...examples]);
  for (const value of boundary) samples.add("x" + value + "A_0" + value + "い");
  const files = readdirSync("src", { recursive: true })
    .filter(f => f.endsWith(".ts") && !f.endsWith(".test.ts") && !/(^|\/)(__tests__|public)\//.test(f)).sort();
  const identifiers = new Set();
  for (const name of files) {
    const file = "src/" + name;
    samples.add(file);
    const source = ts.createSourceFile(file, readFileSync(file, "utf8"), ts.ScriptTarget.Latest);
    assert.equal(source.parseDiagnostics.length, 0, file);
    function visit(node) {
      if (ts.isRegularExpressionLiteral(node)) {
        const literal = node.text;
        const end = literal.lastIndexOf("/");
        const pattern = literal.slice(1, end), flags = literal.slice(end + 1);
        if (!patterns.has(literal)) patterns.set(literal, { pattern, flags, locations: [] });
        const { line, character } = source.getLineAndCharacterOfPosition(node.getStart(source));
        patterns.get(literal).locations.push([file, line + 1, character + 1]);
      } else if (ts.isIdentifier(node) && node.text.length <= 32) {
        identifiers.add(node.text);
      }
      ts.forEachChild(node, visit);
    }
    visit(source);
  }
  // Deterministic sample across the entire source tree, including non-ASCII
  // delimiters, repeated matches and word-boundary transitions.
  const words = [...identifiers].sort();
  for (let i = 0; samples.size < 1500; ++i) {
    assert.ok(i < words.length);
    const word = words[Math.floor(i * words.length / 1500)];
    samples.add(word + boundary[i % boundary.length] + word);
  }
  return { files: files.length, patterns: [...patterns.values()], inputs: [...samples] };
}

// Non-Unicode RegExp can match half of an emoji. Strict JSON readers reject
// unpaired surrogate escapes, so encode just these strings as code units.
function captured(text) {
  if (text === undefined) return null;
  if (text.isWellFormed()) return text;
  return { utf16: Array.from({ length: text.length }, (_, i) => text.charCodeAt(i)) };
}

function regexCases() {
  const { files, inputs, patterns } = inventory();
  let literals = 0;
  for (const item of patterns) {
    literals += item.locations.length;
    const re = new RegExp(item.pattern, item.flags);
    item.matches = [];
    for (const [index, input] of inputs.entries()) {
      re.lastIndex = 0;
      // matchAll advances correctly after a zero-width global match.
      const hits = re.global ? [...input.matchAll(re)] : [re.exec(input)].filter(Boolean);
      if (hits.length) item.matches.push([index, hits.map(hit => [hit.index, ...hit.map(captured)])]);
    }
    assert.ok(item.matches.length, "Add a positive sample for " + re);
  }
  console.log(files, "TypeScript files,", literals, "regex literals,", patterns.length, "unique ×", inputs.length);
  return { inputs, patterns };
}

function textCases() {
  const locale = "en-US";
  return {
    locale, sortedUTF16: [...boundary].sort(),
    strings: boundary.map(input => ({
      input, length: input.length, lower: input.toLowerCase(),
      NFC: input.normalize("NFC"), NFD: input.normalize("NFD"),
      NFKC: input.normalize("NFKC"), NFKD: input.normalize("NFKD"),
      compare: boundary.map(other => input.localeCompare(other, locale)),
    })),
  };
}

function pathCases(api, base) {
  return [
    "", ".", "..", "../..", "./a/./b/../c/", "/", "//", "//host/share/x", "/repo/日本語/😀.tsx",
    "src/a.b.ts", ".hidden", "trailing.", "./src\\dir/../x", "C:\\", "C:\\repo\\Src\\a.cpp",
    "c:/REPO/src/../file.ts", "D:/other/file", "\\root\\child", "\\\\server\\share\\a\\..\\b.txt",
    "\\\\?\\C:\\long\\x", "a b//c/", "name:part", "src/../include/.config.json",
  ].map(input => {
    const resolved = api.resolve(base, input);
    return {
      base, input, normalize: api.normalize(input), isAbsolute: api.isAbsolute(input),
      basename: api.basename(input), dirname: api.dirname(input), extname: api.extname(input),
      parse: api.parse(input), join: api.join(base, input), resolve: resolved, relative: api.relative(base, resolved),
    };
  });
}

// JSON.parse names what it met and where. Texts which it accepts have no message. A message can
// quote half of an emoji, which turns into U+FFFD wherever Node writes it out.
function jsonCases() {
  const cut = "{\"a\":[1,-0.5e+3,true,false,null,\"x\\u0041\\n\"],\"b\":{}}";
  const texts = [
    "", " ", "undefined", "NaN", "Infinity", "[object Object]", "{", "[", "[1", "[1,", "[1,]", "[1 2]", "[,1]", "{}}", "[] []", "1 2",
    "{a:1}", "{'a':1}", "{\"a\"}", "{\"a\" 1}", "{\"a\":}", "{\"a\":1", "{\"a\":1,", "{\"a\":1,}", "{\"a\":1 \"b\":2}", "{,}", "{\"a\":1]",
    "nul", "nulL", "tru e", "falsy", "-", "-a", "01", "1.", "1.e1", "1e", "1e+", "+1", ".5", "--1", "0x1", "\"", "\"a", "\"\\", "\"\\x\"",
    "\"\\u12\"", "\"\\u12G4\"", "\"a\tb\"", "\"a\nb\"", "'a'", "\n\n [\r\n  1,\r  x]", "日本語", "{\"日本\": 😀}", "[\"😀\", x]", "\uFEFF{}",
    "{\"long\": \"0123456789\", oops: 1, \"tail\": \"0123456789\"}", "0123456789", "x".repeat(20), "x".repeat(21), "[1,2,3,4,5,6,7,8,9,10,abc]",
    "// comment\n{}", "{\"a\":1}/* */", "<html>", ...Array.from({ length: cut.length }, (_, at) => cut.slice(0, at)),
  ];
  return texts.flatMap(text => {
    try { JSON.parse(text); return []; }
    catch (error) { return [{ text, message: error.message.toWellFormed() }]; }
  });
}

export function javascript(dest) {
  mkdirSync(dest, { recursive: true });
  const save = (name, data) => writeFileSync(join(dest, name + ".json"), JSON.stringify(data) + "\n");
  save("text", textCases());
  save("json", jsonCases());
  save("path", { posix: pathCases(posix, "/repo"), win32: pathCases(win32, "C:\\repo") });
  const { inputs, patterns } = regexCases();
  // Keep each expression on a separate line for reviewing regenerated data.
  const rows = values => values.map(value => JSON.stringify(value)).join(",\n");
  writeFileSync(join(dest, "regex.json"),
    '{"inputs":[\n' + rows(inputs) + '\n],"patterns":[\n' + rows(patterns) + "\n]}\n");
}
