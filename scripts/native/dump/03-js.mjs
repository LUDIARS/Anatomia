// Additional Node 22 oracles for the public JS contracts outside golden/js.
import assert from "node:assert/strict";
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { posix, win32 } from "node:path";
import { gzipSync } from "node:zlib";
import { regexSourceProblem } from "../../../dist/domains/regex-source.js";

assert.equal(process.versions.node.split(".")[0], "22");
const args = process.argv.slice(2);
assert.ok(!args.length || (args.length === 1 && args[0] === "--check"));
const dir = new URL("../../../native/tests/golden/03/", import.meta.url);
const file = new URL("js.json", dir);

const errors = [
  ["(?i)auth"], ["(?i:a)"], ["("], ["a)", "ig"], ["["], ["[x"], ["[z-a]"],
  ["a{3,2}"], ["*foo"], ["a++"], ["(?>a)"], ["(?<1name>a)"], ["(?<x>a)(?<x>b)"],
  ["(?<x>a)|(?<x>b)"], ["\\"], ["\\p{Bogus}", "u"], ["\\k<x>", "u"],
  ["\\1", "u"], ["\\xZZ", "u"], ["\\u{110000}", "u"], ["\\a", "u"],
  ["a{", "u"], ["{", "u"], ["}", "u"], ["[\\d-a]", "u"], ["(?=a)+", "u"],
  ["a{1,3", "u"], ["a{,2}", "u"], ["\\p{ASCII", "u"], ["\\c0", "u"],
  ["[\\p{X}]", "u"], ["\\d[z-a]", "u"], ["\\u{1f600}\\a", "u"], ["[^\\q{aa}]", "v"],
  ["[a&&]", "v"], ["[a-]", "v"], ["a", "zz"], ["a", "gg"], ["", "vu"],
].map(([pattern, flags = ""]) => {
  try {
    new RegExp(pattern, flags);
  } catch (e) {
    assert.ok(e instanceof SyntaxError);
    if (!flags) assert.ok(regexSourceProblem(pattern).startsWith(e.message));
    return { pattern, flags, message: e.message };
  }
  throw new Error("expected a Node 22 SyntaxError for " + pattern);
});

const operations = [
  ["(?<a>a)?(?<b>b)", "g", "abb", "$<b>$<a>-$<unknown>-$0-$01-$10-$$-$&-$'-$BACK", 12],
  ["(,)|(\\s+)", "g", ",a b,,c", "[$1:$2:$3]", 6],
  ["(?:)", "gu", "a😀bc", "#", 8], ["(?:)", "g", "a😀bc", "#", 8],
  ["(?=b)", "y", "aba", "X", 5], ["^", "", "abc", "$&", 0],
  ["^$", "", "", "empty", 3], ["x", "", "", "", 1], ["x", "y", "axbxx", "_", 3],
  ["(a)(b)(c)(d)(e)(f)(g)(h)(i)(j)", "d", "abcdefghij", "$10:$01:$11:$$", 15],
  ["(?<=🍊)a", "gu", "🍊aa", "$<missing>", 2], ["[\\p{ASCII}&&\\p{Letter}]", "gv", "やAz", "x", 4],
  ["😀+", "g", "😀😀", "[X]", 4], ["(?<名>猫)(.)", "gu", "猫🐈猫犬", "$<名>/$2", 6],
].map(([pattern, flags, input, raw, limit]) => {
  const replacement = raw.replace("BACK", String.fromCharCode(96));
  const regex = new RegExp(pattern, flags);
  const units = str => Array.from({ length: str.length }, (_, i) => str.charCodeAt(i));
  regex.lastIndex = 1;
  const split = input.split(regex, limit).map(item => item === undefined ? null : units(item));
  const afterSplit = regex.lastIndex;
  const replaced = units(input.replace(regex, replacement));
  const afterReplace = regex.lastIndex;
  regex.lastIndex = 1;
  const callback = units(input.replace(regex, match => "<$&" + match + ">"));
  return { pattern, flags, input, replacement, limit, split, afterSplit, replaced, afterReplace, callback };
});

const paths = {};
for (const [name, api, base] of [["posix", posix, "/a/b"], ["win32", win32, "C:\\a\\b"]]) {
  paths[name] = ["//x", "///x", "/..", "/...", ".x.", "a/../", "C:", "c:..", "c:one\\..\\two",
    "//server/foo.exe", "//server///share/file", "//?/C:/../", "//./COM1:", "C:\\..", "\\foo",
    "AUX:log", "NUL/", "COM1:", "a/../b:/c", "foo:/", "dir/file.ts/", "a/b/../.env",
    "C:/A/B/İ", "c:/a/β/😊", "../foo/..", "c:\\", "a//b//c"].map(input => {
    const resolved = api.resolve(base, input);
    return { base, input, normalize: api.normalize(input), isAbsolute: api.isAbsolute(input),
      basename: api.basename(input), dirname: api.dirname(input), extname: api.extname(input),
      parse: api.parse(input), join: api.join(base, input), resolve: resolved, relative: api.relative(base, resolved),
      suffixes: [".ts", "file.ts", input, ".exe", "x"].map(s => [s, api.basename(input, s)]) };
  });
}

const keys = ["a", "32", "4294967295", "-0", "8", "4294967294", "", "0", "1e1", "01",
  "012", "99999999999999999999", "+1", "１", "00", "b", "3"];
const ordered = Object.fromEntries(keys.map((k, i) => [k, i]));
const bytes = Buffer.from("Cache\u0000日本語😀\n".repeat(12));
const data = { errors, operations, paths, keys, ordered: JSON.stringify([ordered, { nested: ordered }]),
  bytes: [...bytes], gzip: [...gzipSync(bytes)] };
const json = JSON.stringify(data, null, 2) + "\n";
if (args.length) assert.equal(readFileSync(file, "utf8"), json);
else {
  mkdirSync(dir, { recursive: true });
  writeFileSync(file, json);
}
console.log("03-js", args.length ? "checked" : "generated", errors.length, "errors,",
  operations.length, "operations,", paths.posix.length + paths.win32.length, "paths, keys and gzip");
