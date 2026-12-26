// Run after building dist/ with Node 22. --check never modifies the committed reference.
import { mkdir, readFile, writeFile } from "node:fs/promises";
import { dirname, join } from "node:path";
import { assignAnchorId } from "../../../dist/dag/hash.js";
import { filesContentKey } from "../../../dist/graph/cache.js";
import { fromRepoRelative, normalizeSlashes, toRepoRelative } from "../../../dist/fs/repo-path.js";
import {
  ANALYZED_SOURCE_EXTS, CPP_SOURCE_EXTS, FINGERPRINT_SOURCE_EXTS, PROFILE_SOURCE_EXTS, TS_FAMILY_EXTS,
} from "../../../dist/fs/source-extensions.js";
import { EXCLUDE_DIRS } from "../../../dist/fs/walk.js";

const args = process.argv.slice(2);
if (args.length > 1 || (args.length && args[0] !== "--check")) {
  throw new Error("usage: node scripts/native/dump/01-fs.mjs [--check]");
}
if (process.versions.node.split(".")[0] !== "22") throw new Error("Use Node.js 22 for golden data");

const paths = [
  ["E:/repo/src/a.ts", "E:/repo"], ["src/a.ts", "E:/repo"], ["E:\\repo\\src\\a.ts", "E:\\repo\\"],
  ["E:/src/a.ts", "E:/"], ["src/a.ts", "E:/"], ["/src/a.ts", "/"], ["src/a.ts", "/"],
  ["E:/Repo/src/a.ts", "e:/repo"], ["/repo/src/a.ts", "/Repo"], ["D:/other/a.ts", "E:/repo"],
  ["<diff>", "E:/repo"], ["./a/b/", "/repo"], ["E:/repo/src/../a.ts", "E:/repo"],
  ["E:/repo/../private.txt", "E:/repo"], ["src/../../private.txt", "E:/repo"], ["..", "/repo"],
  ["E:/already/abs.ts", "E:/repo"], ["/repo", "/repo"], ["/repo2/top", "/repo"],
  ["C:/É😀/src/Ａ.ts", "c:/é😀"], ["D:/İ/x", "d:/i\u0307"], ["././a//b/", "./a/"],
  ["\\\\HOST\\Share\\dir\\a.ts", "//host/share"], ["//host///share/../../a", "//HOST/share"],
  ["///host/share/a", "/host"], ["//./share/../a", "/repo"], ["//?/C:/../a", "/repo"],
  ["D:", "E:/repo"], ["D:relative", "/repo"], ["E:/", "/repo"], ["", "/repo"], ["a/..", "/repo"],
  ["../escape", ""], ["./", "./"], ["/", "/"], ["\\", "/"], ["//", "/"], ["../a/../b", "/repo"],
].map(([path, root]) => {
  const row = { path, root, slashes: normalizeSlashes(path), relative: toRepoRelative(path, root) };
  try {
    row.restored = fromRepoRelative(path, root);
  } catch (error) {
    if (!(error instanceof Error)) throw error;
    row.error = error.message;
  }
  return row;
});

// Exercise the real Node consumers with two fixed checkout locations and one detached body.
const checkouts = ["/tmp/checkout-a", "E:/worktrees/checkout-b"].map(root => {
  const path = root + "/src/a.ts";
  const contentHash = "0123456789abcdef";
  const files = [{ path, contentHash }];
  const normalized = "(statement_block (return_statement (number 1)))";
  const fn = { name: "alpha", bodyAst: { parent: null } };
  const anchor = assignAnchorId(fn, normalized, toRepoRelative(path, root));
  return {
    root, path, contentHash, normalized, signature: fn.signatureShape, anchor,
    relativeKey: filesContentKey(files, root), absoluteKey: filesContentKey(files),
  };
});

const data = {
  paths, checkouts,
  extensions: {
    cpp: [...CPP_SOURCE_EXTS], ts: [...TS_FAMILY_EXTS], analyzed: [...ANALYZED_SOURCE_EXTS],
    profile: [...PROFILE_SOURCE_EXTS], fingerprint: [...FINGERPRINT_SOURCE_EXTS],
  },
  excludeDirs: [...EXCLUDE_DIRS],
};
const output = join(import.meta.dirname, "../../../native/tests/golden/01/fs.json");
const bytes = Buffer.from(JSON.stringify(data, null, 2) + "\n");
if (args.length) {
  if (!(await readFile(output)).equals(bytes)) throw new Error("fs.json differs from the Node reference");
} else {
  await mkdir(dirname(output), { recursive: true });
  await writeFile(output, bytes);
}
console.log("fs.json", args.length ? "verified" : "generated", paths.length, "paths,", checkouts.length, "checkouts");
