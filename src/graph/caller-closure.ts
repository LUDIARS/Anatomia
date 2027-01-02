/**
 * Transitive callers of many anchors over one already-built graph.
 *
 * The result per anchor equals what repeated `callers <anchor>` invocations
 * walked `depth` levels would collect, without re-analyzing the repository per
 * symbol. A recursive function lists itself, as `callers` does.
 *
 * SRP: reverse `calls` traversal only — no lookup by name, no hit shaping.
 */

import type { AnchorId } from "../types.js";
import type { CodeGraphQuery } from "./query.js";

export async function callerClosure(
  graph: CodeGraphQuery,
  anchors: Iterable<AnchorId>,
  depth: number,
): Promise<Record<AnchorId, AnchorId[]>> {
  const direct = new Map<AnchorId, AnchorId[]>();
  const directCallers = async (anchor: AnchorId): Promise<AnchorId[]> => {
    let known = direct.get(anchor);
    if (!known) {
      known = [...new Set((await graph.predecessors(anchor, "calls")).map((node) => node.id))];
      direct.set(anchor, known);
    }
    return known;
  };

  const out: Record<AnchorId, AnchorId[]> = {};
  for (const anchor of [...new Set(anchors)].sort()) {
    const seen = new Set<AnchorId>();
    let frontier: AnchorId[] = [anchor];
    for (let level = 0; level < depth && frontier.length > 0; level++) {
      const next: AnchorId[] = [];
      for (const current of frontier) {
        for (const caller of await directCallers(current)) {
          if (seen.has(caller)) continue;
          seen.add(caller);
          next.push(caller);
        }
      }
      frontier = next;
    }
    out[anchor] = [...seen].sort();
  }
  return out;
}
