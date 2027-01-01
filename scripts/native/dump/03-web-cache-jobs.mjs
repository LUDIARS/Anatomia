// Node 22 is the oracle for the queue that prepares web caches one after the other.
import { mkdir, readFile, writeFile } from "node:fs/promises";
import { dirname } from "node:path";
import { fileURLToPath } from "node:url";
import { PrepareQueue } from "../../../dist/web-cache/prepare-queue.js";

const out = fileURLToPath(new URL("../../../native/tests/golden/03/web-cache/jobs.json", import.meta.url));
const check = process.argv.includes("--check");
const now = Date.UTC(2026, 0, 2, 3, 4, 5, 6);

// The test runs the same rounds: every third project fails, by its number, and p7 is asked for twice.
async function rounds() {
  const phases = [];
  let queue;
  queue = new PrepareQueue(async (id, setPhase) => {
    const running = () => queue.jobs().find(job => job.state === "running");
    if (id === "p1") phases.push(running());
    setPhase("building views");
    if (id === "p1") phases.push(running());
    const number = Number(id.slice(1));
    if (number % 3 === 0) throw new Error("no such project \"" + id + "\"");
    return { views: number, counts: { graph: number, 日本: 1 } };
  }, { now: () => now });
  const result = [];
  const settled = async () => { while (queue.active || queue.jobs().some(job => job.state === "queued")) await new Promise(done => setImmediate(done)); };
  for (const [first, last] of [[1, 8], [7, 40]]) {
    const ids = [];
    for (let i = first; i <= last; ++i) ids.push(queue.enqueue("p" + i).id);
    const again = queue.enqueue("p" + last);
    await settled();
    result.push({ first, last, ids, again: again.id, jobs: queue.jobs(), active: queue.active });
  }
  return { now, phases, rounds: result };
}

const bytes = JSON.stringify(await rounds(), null, 1) + "\n";
if (check) {
  if (await readFile(out, "utf8") !== bytes) throw new Error("Golden differs: " + out);
} else {
  await mkdir(dirname(out), { recursive: true });
  await writeFile(out, bytes);
}
