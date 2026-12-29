// Optional live peer for the standalone CTest. The C++ test never needs a Node runtime.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtemp, readFile, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { replayKnowledgeLog, writeKnowledgeTransaction } from "../../../dist/knowledge/log.js";

const peer = resolve(process.argv[2]);
const original = await readFile(new URL("../golden/08/transactions.jsonl", import.meta.url), "utf8");
const expected = replayKnowledgeLog(original);
const drafts = expected.transactions.map(({ schemaVersion, transactionHash, previousHead, ...draft }) => draft);
const cwd = await mkdtemp(join(tmpdir(), "knowledge-peer-"));
try {
  const log = join(cwd, "transactions.jsonl");
  let head = null;
  for (const draft of drafts) head = (await writeKnowledgeTransaction(log, draft, head)).transactionHash;
  assert.equal(await readFile(log, "utf8"), original);
  execFileSync(peer, { cwd, stdio: "inherit" });
  const mixed = await readFile(join(cwd, "mixed.jsonl"), "utf8");
  assert.equal(mixed, original);
  assert.deepEqual(replayKnowledgeLog(mixed), expected);
  const native = join(cwd, "native-first.jsonl");
  const first = replayKnowledgeLog(await readFile(native, "utf8"));
  assert.equal(first.transactions.length, 1);
  head = first.head;
  for (const draft of drafts.slice(1)) head = (await writeKnowledgeTransaction(native, draft, head)).transactionHash;
  const reverse = await readFile(native, "utf8");
  assert.equal(reverse, original);
  await writeFile(log, reverse);
  execFileSync(peer, { cwd, stdio: "inherit" });
  console.log("Node -> C++ -> Node and C++ -> Node -> C++", Buffer.byteLength(reverse), head);
} finally {
  await rm(cwd, { recursive: true, force: true });
}
