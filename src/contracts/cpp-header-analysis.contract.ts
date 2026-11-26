import { extname } from "node:path";
import type { AnalysisContext } from "../core.js";

export default {
  post: (result: AnalysisContext): true | string => {
    for (const file of result.files) {
      if (extname(file.path).toLowerCase() !== ".hpp") continue;
      for (const fn of file.functions) {
        if (fn.id === null || !result.graph.raw.nodes.has(fn.id)) {
          return "an analyzed header function is missing from the graph";
        }
      }
    }
    return true;
  },
};
