import { ANALYZED_SOURCE_EXTS, FINGERPRINT_SOURCE_EXTS } from "../../fs/source-extensions.js";

export default {
  pre: (): true | string => {
    for (const ext of ANALYZED_SOURCE_EXTS) {
      if (!FINGERPRINT_SOURCE_EXTS.has(ext)) return "an analyzed extension is missing from the fingerprint";
    }
    return true;
  },
};
