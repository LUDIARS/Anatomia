/**
 * src/adapters/web/routes/health.ts — Fixed-shape liveness route (AIFormat RULE_SRE §2).
 *
 * Route:
 *   GET /api/health   { ok: true, service: "anatomia", version }
 *
 * `version` comes from EXCUBITOR_SERVICE_VERSION (trimmed); blank or unset reports
 * "unknown". createApp mounts this before request usage, access tracking and the
 * mutation auth gate, so a health probe is never recorded, never keeps an idle warm
 * server alive, and never needs a token.
 *
 * SRP: the liveness response only. No analysis state is read.
 */

import type { Hono } from "hono";

/** Mount the fixed-shape liveness route on `app`. */
export function mountHealthRoute(app: Hono): void {
  const version = process.env["EXCUBITOR_SERVICE_VERSION"]?.trim() || "unknown";
  app.get("/api/health", (c) => c.json({ ok: true, service: "anatomia", version }));
}
