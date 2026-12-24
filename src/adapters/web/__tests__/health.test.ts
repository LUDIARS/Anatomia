/**
 * Fixed-shape liveness route (routes/health.ts) through the real createApp wiring.
 * Hermetic: no live server, no network.
 */

import { describe, it, expect, afterEach, vi } from "vitest";
import { createApp } from "../server.js";
import type { AnalysisContext } from "../../../core.js";

/** Minimal single-context fixture — the health route reads no analysis state. */
function minimalCtx(): AnalysisContext {
  return {
    repoPath: "/fixture",
    graph: {
      allNodes: async () => [],
      edgesFrom: async () => [],
    },
    files: [],
    functions: [],
    domains: [],
    links: [],
    specClauses: [],
  } as unknown as AnalysisContext;
}

const ENV_KEYS = ["EXCUBITOR_SERVICE_VERSION", "ANATOMIA_WEB_TOKEN"] as const;
const saved = Object.fromEntries(ENV_KEYS.map((key) => [key, process.env[key]]));

afterEach(() => {
  for (const key of ENV_KEYS) {
    if (saved[key] === undefined) delete process.env[key];
    else process.env[key] = saved[key];
  }
});

describe("GET /api/health", () => {
  it("returns exactly ok, service and version", async () => {
    process.env.EXCUBITOR_SERVICE_VERSION = " 1.2.3 ";
    const res = await createApp(minimalCtx()).request("/api/health");
    expect(res.status).toBe(200);
    const body = await res.json();
    expect(body).toStrictEqual({ ok: true, service: "anatomia", version: "1.2.3" });
    expect(Object.keys(body)).toHaveLength(3);
  });

  it("reports unknown when the version variable is empty or unset", async () => {
    process.env.EXCUBITOR_SERVICE_VERSION = "   ";
    const blank = await (await createApp(minimalCtx()).request("/api/health")).json();
    expect(blank.version).toBe("unknown");

    delete process.env.EXCUBITOR_SERVICE_VERSION;
    const unset = await (await createApp(minimalCtx()).request("/api/health")).json();
    expect(unset.version).toBe("unknown");
  });

  it("answers 200 without a token when ANATOMIA_WEB_TOKEN is set", async () => {
    process.env.ANATOMIA_WEB_TOKEN = "s3cret-web-token";
    const res = await createApp(minimalCtx()).request("/api/health");
    expect(res.status).toBe(200);
  });

  it("does not count as access for the idle shutdown", async () => {
    const onAccess = vi.fn();
    const app = createApp(minimalCtx(), undefined, undefined, onAccess);
    const res = await app.request("/api/health");
    expect(res.status).toBe(200);
    expect(onAccess).not.toHaveBeenCalled();
  });
});
