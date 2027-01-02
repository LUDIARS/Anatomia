/**
 * src/adapters/__tests__/web-failure.test.ts — a project that is not registered
 * and a project whose analysis failed are answered differently on every route.
 */

import { afterAll, beforeAll, describe, expect, it, vi } from "vitest";
import { mkdtemp, mkdir, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { ProjectManager, ProjectRegistry } from "../../project/index.js";
import { createApp } from "../web/server.js";

const routes: Array<[string, (id: string) => [string, RequestInit?]]> = [
  ...["summary", "hotspots", "spec-links", "domains", "review", "vis-data", "domain-view", "modules",
    "access-patterns", "branch-diff", "branches", "screens"]
    .map((name): [string, (id: string) => [string]] => [name, (id) => [`/api/projects/${id}/${name}`]]),
  ["graph", (id) => [`/api/graph?project=${id}`]],
  ["metrics", (id) => [`/api/metrics?project=${id}`]],
  ["context", (id) => [`/api/context?project=${id}`]],
  ["verify", (id) => ["/api/verify", post({ project: id, diff: "--- a/x\n+++ b/x\n" })]],
  ["integral", (id) => ["/api/integral", post({ project: id, entry: { ref: "a", scope: "function" } })]],
  ["test-suggestions", (id) => [`/api/projects/${id}/test-suggestions`, post({})]],
];

function post(body: unknown): RequestInit {
  return { method: "POST", headers: { "content-type": "application/json" }, body: JSON.stringify(body) };
}

let home: string;
let app: ReturnType<typeof createApp>;

beforeAll(async () => {
  home = await mkdtemp(join(tmpdir(), "anatomia-web-failure-"));
  const repo = join(home, "repo");
  await mkdir(repo);
  await writeFile(join(repo, "a.ts"), "export function a(): number { return 1; }\n");
  const manager = new ProjectManager(new ProjectRegistry(), { homeDir: join(home, "home"), analyzeOptions: { quiet: true } });
  await manager.addProject({ rootPath: repo, name: "broken" });
  const fail = async (): Promise<never> => { throw new Error(`cannot read ${repo}`); };
  // Everything a route can ask of the analysis fails, the way it does when the
  // source tree cannot be read. Unknown ids still go through resolveId.
  for (const name of ["getContext", "summary", "cachedArtifact", "fingerprint"] as const) {
    vi.spyOn(manager, name).mockImplementation(async (id?: string) => {
      manager.resolveId(id);
      return fail();
    });
  }
  app = createApp(manager);
});

afterAll(async () => {
  vi.restoreAllMocks();
  await rm(home, { recursive: true, force: true });
});

describe.each(routes)("%s", (_name, request) => {
  it("answers 404 with the id for an unknown project", async () => {
    const res = await app.request(...request("nope"));
    expect(res.status).toBe(404);
    expect(await res.json()).toEqual({ error: 'no such project "nope"' });
  });

  it("answers 500 without local paths when the analysis failed", async () => {
    const res = await app.request(...request("broken"));
    expect(res.status).toBe(500);
    const text = await res.text();
    expect(JSON.parse(text)).toEqual({ error: expect.stringContaining("failed on the server") });
    expect(text).not.toContain(home);
  });
});
