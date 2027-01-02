/**
 * src/adapters/web/failure.ts — the answer for a request that threw.
 *
 * Routes let an error through instead of catching it, so every one of them
 * tells the two cases apart in the same way:
 *   404 `no such project "<id>"`  the project is not registered
 *   500                           it is, but the work failed; the cause goes to
 *                                 the log, because messages can hold local paths
 *
 * SRP: error → HTTP answer. No routing, no analysis.
 */

import type { Context } from "hono";
import { HTTPException } from "hono/http-exception";
import { UnknownProjectError } from "../../project/unknown-project.js";
import { vgWrite } from "../../obs/vestigium.js";

export function answerFailure(error: Error, c: Context): Response {
  if (error instanceof HTTPException) return error.getResponse();
  if (error instanceof UnknownProjectError) {
    return c.json({ error: `no such project "${error.projectId ?? ""}"` }, 404);
  }
  vgWrite("error", "anatomia request failed", {
    method: c.req.method, path: c.req.path, error: error.stack ?? String(error),
  });
  return c.json({ error: "the request failed on the server; the cause is in its log" }, 500);
}
