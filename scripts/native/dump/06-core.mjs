// Node 22 oracle for the OKF corpus, stable identities, V8 messages and cache keys.
import { mkdirSync, readFileSync, readdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { fileURLToPath } from "node:url";
import { parseOkfContent } from "../../../dist/knowledge/okf-parser.js";
import * as identity from "../../../dist/knowledge/identity.js";
import { regexSourceProblem } from "../../../dist/domains/regex-source.js";
import { hashOntology, detectionCacheKey } from "../../../dist/domains/cache.js";
import { BUILTIN_DOMAINS } from "../../../dist/domains/ontology.js";
import { specLinkContentKey, specLinkCacheKey } from "../../../dist/spec/cache.js";
if (process.versions.node.split(".")[0] !== "22") throw new Error("Use Node 22");
const root = fileURLToPath(new URL("../../../native/", import.meta.url));
const dir = join(root, "fuzz/knowledge/corpus/okf_parser");
const out = join(root, "tests/golden/06");
const check = process.argv.includes("--check");
if (!check) mkdirSync(out, { recursive: true });
function emit(file, value) {
  const path = join(out, file);
  const content = JSON.stringify(value, null, 2) + "\n";
  if (!check) writeFileSync(path, content);
  else if (readFileSync(path, "utf8") !== content) throw new Error("Mismatch " + file);
  console.log(file);
}
const okf = {};
for (const name of readdirSync(dir).sort()) {
  try {
    okf[name] = parseOkfContent(readFileSync(join(dir, name), "utf8"), name);
  } catch (error) {
    okf[name] = { error: error.message };
  }
}
emit("okf.json", okf);
const patterns = ["(?i)log|logger", "(?im)hello", "[unclosed", "(", ")", "*", "[z-a]", "a{3,2}", "a\\", "(?<a>x)(?<a>y)", "(?P<x>a)", "a**", "[Aa]uth", "(?<=a)b", ".*"];
emit("regex.json", patterns.map(source => ({ source, problem: regexSourceProblem(source) })));
const project = "repo";
const key = "_Ｆoo : 🦉";
const ontology = { domains: new Map(BUILTIN_DOMAINS.map(def => [def.name, def])) };
const spec = [{ path: "a\\b.md", content: "題" }];
const files = [{ path: "Z:/root/a.cpp", contentHash: "source", hash: "ast" }];
emit("core.json", {
  domain: identity.domainEntityId(project, key),
  program: identity.programDomainEntityId(project, key),
  entry: identity.entryPointEntityId(project, key),
  scene: identity.sceneEntityId(project, key),
  element: identity.sceneElementEntityId(project, "map", key),
  symbol: identity.codeSymbolEntityId(project, "cpp", key, "a.cpp"),
  document: identity.specDocumentEntityId(project, key),
  clause: identity.specClauseEntityId(project, key),
  ontology: hashOntology(ontology),
  detection: detectionCacheKey(files, ontology, "z:\\root"),
  content: specLinkContentKey(spec, files, "model", "x\\y"),
  cache: specLinkCacheKey(spec, files, "model", "x\\y"),
});
