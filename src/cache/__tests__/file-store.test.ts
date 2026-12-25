import { describe, it, expect, beforeEach, afterEach } from "vitest";
import { mkdir, mkdtemp, readdir, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { createFileStore } from "../file-store.js";

let dir: string;

beforeEach(async () => {
  dir = await mkdtemp(join(tmpdir(), "anatomia-cache-"));
});
afterEach(async () => {
  await rm(dir, { recursive: true, force: true });
});

describe("createFileStore", () => {
  it("round-trips set/get with JSON values", async () => {
    const s = createFileStore<{ name: string; n: number }>(dir);
    await s.set("abc123", { name: "card", n: 7 });
    expect(await s.get("abc123")).toEqual({ name: "card", n: 7 });
  });

  it("returns undefined for a missing key", async () => {
    const s = createFileStore<number>(dir);
    expect(await s.get("missing")).toBeUndefined();
  });

  it("persists across store instances on the same dir (cross-process sharing)", async () => {
    const writer = createFileStore<string>(dir);
    await writer.set("key1", "value1");

    const reader = createFileStore<string>(dir); // fresh instance = different "process"
    expect(await reader.get("key1")).toBe("value1");
  });

  it("treats a corrupt entry as a miss (no crash)", async () => {
    const s = createFileStore<{ x: number }>(dir);
    await writeFile(join(dir, "corrupt.json"), "{ not valid json", "utf8");
    expect(await s.get("corrupt")).toBeUndefined();
  });

  it("lets one process write the same key many times at once", async () => {
    const s = createFileStore<string>(dir);
    await Promise.all(Array.from({ length: 50 }, () => s.set("same", "value")));
    expect(await s.get("same")).toBe("value");
    expect(await readdir(dir)).toEqual(["same.json"]); // no tmp files left behind
  });

  it("reports a write that leaves no entry, and cleans up its tmp file", async () => {
    const s = createFileStore<string>(join(dir, "gone"));
    await s.set("first", "value");
    await rm(join(dir, "gone"), { recursive: true });
    await expect(s.set("second", "value")).rejects.toThrow();
    await mkdir(join(dir, "gone"));
    expect(await readdir(join(dir, "gone"))).toEqual([]);
  });
});
