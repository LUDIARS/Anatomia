// Node 22 is the oracle for both the on-disk envelopes and the ordered in-memory results.
import { mkdir, mkdtemp, readFile, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import {
  aliasKeys, buildDomainMapIndex, clearDomainMapMemo, formatProjectMap, formatSearchHits,
  katakanaToHiragana, loadDomainMapBundle, normalizeAlias, pathTokens, projectCodesKey,
  queryBigramPairs, searchDomainMap,
} from "../../../dist/map/index.js";
import { tokenizeRelevanceText } from "../../../dist/supply/relevance.js";
import { writeWebCache } from "../../../dist/web-cache/store.js";

const root = fileURLToPath(new URL("../../../", import.meta.url));
const out = join(root, "native/tests/golden/03/map");
const check = process.argv.includes("--check");
const ids = ["ludellus", "figmentum", "pictor", "cernere"];
const now = () => new Date("2026-09-05T00:00:00.000Z");
const roster = { codes: [], error: null };
const rosters = [roster, { codes: [], error: "offline" }, {
  codes: [{ id: "zoo", name: "ZOO", code: "Z" }, { id: "Ábc", name: "ABC", code: "A" }],
  error: null,
}];
const probe = async (key) => ({ dead: null, key, isMainCheckout: true });

async function emit(path, bytes) {
  const target = join(out, path);
  if (check) {
    if (!(await readFile(target)).equals(Buffer.from(bytes))) throw new Error("Golden differs: " + path);
  } else {
    await mkdir(dirname(target), { recursive: true });
    await writeFile(target, bytes);
  }
}

// These are inputs to the separate supply layer. No map scores or postings are
// supplied to native indexing. Unseen tokenizer inputs must fail the test.
const tokenInputs = new Map();
function includeText(text) {
  if (!text) return;
  const normalized = text.normalize("NFKC");
  for (const input of [normalized, katakanaToHiragana(normalized)]) {
    tokenInputs.set(input, tokenizeRelevanceText(input));
  }
}
function results(index, cases) {
  for (const record of index.records) {
    for (const text of [record.name, record.coreDomain, record.description]) includeText(text);
  }
  const searches = cases.map(([query, options = {}, taskText = query.trim()]) => {
    includeText(taskText);
    const hits = searchDomainMap(index, query, options);
    return { query, options, hits, text: formatSearchHits(query, hits), pairs: queryBigramPairs(query) };
  });
  return {
    projects: index.projects, postings: [...index.postings], aliases: [...index.aliasExact], searches,
  };
}

const cases = [
  ["トランポリンカウンターで連続跳躍を数える"],
  ["トランポリン カウンター を直す", {}, "トランポリン カウンター を "],
  ["　ﾄﾗﾝﾎﾟﾘﾝｶｳﾝﾀｰ　"], ["とらんぽりんかうんたー"], ["切り絵"],
  ["切り絵のデモを実装する", { limit: 6 }, "切り絵のデモを "],
  ["切り絵のデモを実装する", { limit: 12 }, "切り絵のデモを "],
  ["切り絵のデモ", { projects: ["figmentum"] }], ["切り絵のデモ", { projects: [] }],
  ["切り絵のデモ", { projects: ["unknown"] }], ["切り絵のデモ", { limit: 1.9 }],
  ["切り絵のデモ", { limit: 0 }], ["切り絵のデモ", { limit: -1 }], ["切り絵のデモ", { limit: 0.5 }],
  ["切り絵切り絵"], ["　"], ["調査する", {}, " "], ["unknown-xyz"],
  ["renderer/lib/jump"], ["kirie-transform"], ["sdf geometry"], ["デモ"],
];

// Exercise every kind and both locale tie-breaks with equal field weights.
function tieCases() {
  const kinds = ["program-domain", "service", "scene", "spec", "core-domain", "content"];
  const records = kinds.map((kind) => ({ project: "z", kind, name: "test", aliases: aliasKeys("test"),
    coreDomain: null, programDomains: [], paths: [], spec: null, links: [], description: "" }));
  for (const name of ["test Z", "test Á", "test a", "test a"]) {
    records.push({ ...records.at(-1), name, project: "á", description: String(records.length),
      paths: ["one", "two", "three", "four"], links: [
        { kind: "service", project: "x", name: "web", via: "/api" },
        { kind: "project", project: "z", name: "Z", via: "name" },
      ] });
  }
  records.push({ ...records[0], name: "切り", description: "り絵" });
  const index = buildDomainMapIndex([{ project: "z", records }]);
  return { records, ...results(index, [["test", { limit: 50 }], ["test"], ["切り絵"]]) };
}

async function dump(tmp) {
  const sources = ids.map((id) => ({
    id, rootPath: join(root, "src/map/__tests__/fixtures", id), cacheDir: join(tmp, id),
  }));
  const built = await loadDomainMapBundle(sources, { roster, probe, now });
  for (const map of built.maps) {
    const dir = join(tmp, map.project);
    await writeWebCache(dir, map.project, map.sourceKey, { "domain-map": map }, now().toISOString());
    const relative = join(map.project, "web/domain-map.json");
    await emit(relative, await readFile(join(tmp, relative)));
  }
  clearDomainMapMemo();
  const duplicate = { ...sources[0], id: "ludellus-012345abcdef" };
  const { index, maps, notes } = await loadDomainMapBundle([duplicate, ...sources], { roster, probe, now });
  const aliases = ["　ﾊﾟｰﾃｨｰ　Ａ-Ｂ・C", "切り絵｜デモ／機能", "ABC | DEF ─ 遊び", "😀🐈", "１", "Ａ　猫　ＢＣ",
    "hoge/foo-Bar_v2.ts", "renderer/画面/uni-jump", "ｶﾞｯﾂ・ポーズ", "ａｂｃ．ＤＥＦ", "αβ　—　東京 / 猫 / 大阪"];
  const { records, ...ties } = tieCases();
  const ordering = { ...maps[0], project: "z", records };
  const dir = join(tmp, "ordering");
  await writeWebCache(dir, "z", ordering.sourceKey, { "domain-map": ordering }, now().toISOString());
  await emit("ordering/web/domain-map.json", await readFile(join(dir, "web/domain-map.json")));
  const data = {
    ids, duplicate: duplicate.id, notes, shows: maps.map(formatProjectMap),
    rosters: rosters.map((value) => ({ ...value, key: projectCodesKey(value) })),
    aliases: aliases.map((input) => ({ input, normalized: normalizeAlias(input), keys: aliasKeys(input), path: pathTokens(input) })),
    bundle: results(index, cases), ties, tokenInputs: [...tokenInputs],
  };
  await emit("oracle.json", JSON.stringify(data) + "\n");
  console.log("map: %d fixture caches + ordering, %d records, %d queries, %d tokenizer inputs", maps.length,
    index.records.length + records.length, cases.length + data.ties.searches.length, tokenInputs.size);
}

const tmp = await mkdtemp(join(tmpdir(), "anatomia-map-"));
try {
  await dump(tmp);
} finally {
  await rm(tmp, { recursive: true, force: true });
}
