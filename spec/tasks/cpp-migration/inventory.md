# 移植項目の一覧

`src/` の TypeScript (テストを除く) 439 本・58,267 行を、1 本も漏らさず担当に割り当てた表。origin/main `620406f` の import を機械でたどって作った。

| 扱い | 本 | 行 | 意味 |
|---|---|---|---|
| 移す | 376 | 52,948 | 担当が C++ に写す |
| re-export | 20 | 510 | `index.ts` などの再公開だけ。写さない |
| ブラウザ用の型 | 4 | 188 | 画面の JS の型。画面はそのまま残す |
| 判断B | 2 | 563 | Kuzu。移植対象外 (決定) |
| 判断C | 10 | 1,445 | 開発用の measure・retune・self-analyze に必要な分を移す (決定) |
| 判断G | 27 | 2,613 | CLI・MCP・Web・`scripts/` のどこからも届かない。移植対象外 (決定) |

移植対象の集計は「移す」376 本・52,948 行と「判断C」10 本・1,445 行を合わせた 386 本・54,393 行。再公開だけの `src/domains/retune/index.ts` は公開先で対応を追跡する。開発用 3 コマンドの入口 `scripts/*.mjs` はこの TS 集計の外にある。除外は B・G の各行に限定し、TS は残す。

「dots の実装」は枝 `feat/cpp23-pr-review-input` (`f2381c9`) の状態。**済** は統合したもの (2 本)、**一部** と **参考** (23 本) は決まった入力だけに対応した試作で、C++ は書き直し、正解データだけを使う。何も書いていない「移す」は未着手。

`src/adapters/cli.ts` は 01 に載せてあるが、中身はサブコマンドの持ち主が `cmd_*.cpp` に分けて写す。

この表のほかに、作るものがある: ビルドの枠 (01)、正解データ (02)、JS 互換の部品 (03)。
切り替え (段6) と Node の退役 (段7) は、10 本が終わってから K.M. さんの指示で行う。

## 担当 01: 土台・CLI の入口・MCP

| ファイル | 行 | 扱い | dots の実装 |
|---|---|---|---|
| `src/adapters/augur.ts` | 163 | 移す | 未着手 |
| `src/adapters/cli.ts` | 1999 | 移す | 未着手 |
| `src/adapters/index.ts` | 16 | re-export | — |
| `src/adapters/mcp.ts` | 582 | 移す | 参考 (8 ツールの一部の入力だけ) |
| `src/adapters/refactoring-task-sink.ts` | 73 | 移す | 未着手 |
| `src/adapters/web/contracts/launch-host.contract.ts` | 9 | 移す | 未着手 |
| `src/adapters/web/contracts/runtime.ts` | 187 | 移す | 未着手 |
| `src/adapters/web/contracts/source-target.contract.ts` | 9 | 移す | 未着手 |
| `src/cache/cost-estimate.ts` | 155 | 移す | 参考 (Linux だけ、1 MB まで) |
| `src/cache/embedding.ts` | 97 | 移す | 未着手 |
| `src/cache/file-store.ts` | 56 | 移す | 未着手 |
| `src/cache/index.ts` | 32 | re-export | — |
| `src/cache/instrumented.ts` | 91 | 移す | 未着手 |
| `src/cache/redis-store.ts` | 120 | 移す | 未着手 |
| `src/cache/redis-text-store.ts` | 79 | 移す | 未着手 |
| `src/cache/resolve.ts` | 40 | 移す | 未着手 |
| `src/cache/session-context.ts` | 38 | 移す | 未着手 |
| `src/cache/stats.ts` | 151 | 移す | 参考 (Linux だけ、1 MB まで) |
| `src/cache/store.ts` | 58 | 移す | 未着手 |
| `src/cache/transcript.ts` | 141 | 移す | 参考 (Linux だけ、1 MB まで) |
| `src/contracts/cpp-header-analysis.contract.ts` | 16 | 移す | 未着手 |
| `src/contracts/runtime.ts` | 1 | 移す | 未着手 |
| `src/cost/aggregate.ts` | 105 | 移す | 未着手 |
| `src/cost/feed.ts` | 124 | 移す | 未着手 |
| `src/fs/git-ignore.ts` | 135 | 移す | 未着手 |
| `src/fs/repo-path.ts` | 81 | 移す | 一部 (`normalizeSlashes` だけ) |
| `src/fs/source-extensions.ts` | 23 | 移す | 未着手 |
| `src/fs/walk.ts` | 217 | 移す | 未着手 |
| `src/index.ts` | 59 | re-export | — |
| `src/obs/request-usage-report.ts` | 67 | 移す | 未着手 |
| `src/obs/request-usage.ts` | 48 | 移す | 未着手 |
| `src/obs/vestigium.ts` | 231 | 移す | 未着手 |
| `src/plugins/index.ts` | 6 | re-export | — |
| `src/plugins/loader.ts` | 21 | 移す | 未着手 |
| `src/types.ts` | 611 | 移す | 未着手 |

## 担当 03: JS 互換・地図・web-cache

| ファイル | 行 | 扱い | dots の実装 |
|---|---|---|---|
| `src/adapters/map-cli.ts` | 105 | 移す | 未着手 |
| `src/domains/domain-view-payload.ts` | 95 | 移す | 未着手 |
| `src/domains/view-graph.ts` | 125 | 移す | 未着手 |
| `src/domains/view-modules.ts` | 77 | 移す | 未着手 |
| `src/domains/view.ts` | 143 | 移す | 未着手 |
| `src/map/aliases.ts` | 185 | 移す | 未着手 |
| `src/map/bundle.ts` | 282 | 移す | 未着手 |
| `src/map/content-sources.ts` | 401 | 移す | 未着手 |
| `src/map/format.ts` | 73 | 移す | 未着手 |
| `src/map/index.ts` | 92 | 移す | 未着手 |
| `src/map/inverted-index.ts` | 119 | 移す | 未着手 |
| `src/map/links.ts` | 100 | 移す | 未着手 |
| `src/map/project-codes.ts` | 139 | 移す | 未着手 |
| `src/map/project-roots.ts` | 262 | 移す | 未着手 |
| `src/map/search.ts` | 187 | 移す | 未着手 |
| `src/map/sources.ts` | 570 | 移す | 未着手 |
| `src/map/types.ts` | 105 | 移す | 未着手 |
| `src/web-cache/build.ts` | 148 | 移す | 未着手 |
| `src/web-cache/business-domain-view.ts` | 108 | 移す | 未着手 |
| `src/web-cache/domain-correspondence.ts` | 31 | 移す | 未着手 |
| `src/web-cache/domain-locator-comments.ts` | 47 | 移す | 未着手 |
| `src/web-cache/domain-locator-store.ts` | 123 | 移す | 未着手 |
| `src/web-cache/domain-locator.ts` | 88 | 移す | 未着手 |
| `src/web-cache/entrypoint-view.ts` | 74 | 移す | 未着手 |
| `src/web-cache/graph-split.ts` | 428 | 移す | 未着手 |
| `src/web-cache/module-access.ts` | 69 | 移す | 未着手 |
| `src/web-cache/prepare-queue.ts` | 180 | 移す | 未着手 |
| `src/web-cache/program-domain-view.ts` | 161 | 移す | 未着手 |
| `src/web-cache/program-domains.ts` | 19 | 判断G | — |
| `src/web-cache/scene-modules.ts` | 120 | 移す | 未着手 |
| `src/web-cache/scene-view.ts` | 41 | 移す | 未着手 |
| `src/web-cache/search-corpus.ts` | 100 | 移す | 未着手 |
| `src/web-cache/search.ts` | 193 | 移す | 未着手 |
| `src/web-cache/store.ts` | 234 | 移す | 未着手 |
| `src/web-cache/types.ts` | 313 | 移す | 未着手 |

## 担当 04: 構文解析・DAG・ドメインの再調整

| ファイル | 行 | 扱い | dots の実装 |
|---|---|---|---|
| `src/dag/context-labels.ts` | 83 | 移す | 未着手 |
| `src/dag/diff.ts` | 57 | 移す | 未着手 |
| `src/dag/extract.ts` | 611 | 移す | 参考 (限られた構文だけ) |
| `src/dag/freeze.ts` | 233 | 移す | 未着手 |
| `src/dag/hash.ts` | 62 | 移す | 済 (ハッシュの計算を移した。`FunctionNode` への書き込みは 04) |
| `src/dag/incremental.ts` | 56 | 判断G | — |
| `src/dag/index.ts` | 19 | re-export | — |
| `src/dag/measure.ts` | 238 | 判断C | — |
| `src/dag/merkle.ts` | 70 | 移す | 済 (ハッシュの計算を移した。型の組み立ては 04) |
| `src/dag/normalize.ts` | 397 | 移す | 参考 (限られた構文だけ) |
| `src/dag/parser.ts` | 69 | 移す | 参考 (UTF-8、C# なし) |
| `src/dag/script-types.ts` | 296 | 移す | 未着手 |
| `src/domains/discovery/index.ts` | 7 | 移す | 未着手 |
| `src/domains/discovery/investigate-orphans.ts` | 283 | 移す | 未着手 |
| `src/domains/focused-testing.ts` | 200 | 移す | 未着手 |
| `src/domains/mining.ts` | 133 | 判断G | — |
| `src/domains/organize/index.ts` | 870 | 判断G | — |
| `src/domains/retune/gather.ts` | 55 | 判断C | — |
| `src/domains/retune/graph-stats.ts` | 115 | 判断C | — |
| `src/domains/retune/grouping.ts` | 127 | 移す | 未着手 |
| `src/domains/retune/index.ts` | 22 | 判断C | — |
| `src/domains/retune/llm.ts` | 78 | 移す | 未着手 |
| `src/domains/retune/load-taxonomy.ts` | 38 | 移す | 未着手 |
| `src/domains/retune/pipeline.ts` | 239 | 判断C | — |
| `src/domains/retune/prompts.ts` | 195 | 判断C | — |
| `src/domains/retune/register.ts` | 112 | 移す | 未着手 |
| `src/domains/retune/screens.ts` | 97 | 判断C | — |
| `src/domains/retune/state.ts` | 64 | 判断C | — |
| `src/domains/retune/steps.ts` | 254 | 判断C | — |
| `src/domains/retune/taxonomy-ops.ts` | 163 | 移す | 未着手 |
| `src/domains/retune/taxonomy-store.ts` | 69 | 移す | 未着手 |
| `src/domains/retune/types.ts` | 166 | 判断C | — |
| `src/domains/retune/validation.ts` | 22 | 移す | 未着手 |

## 担当 05: グラフ・プロジェクト・`analyze()`

| ファイル | 行 | 扱い | dots の実装 |
|---|---|---|---|
| `src/core.ts` | 1437 | 移す | 参考 (`verify` の合成した入力だけ) |
| `src/graph/build.ts` | 1019 | 移す | 参考 (直接の呼び出しだけ) |
| `src/graph/cache.ts` | 114 | 移す | 未着手 |
| `src/graph/in-memory.ts` | 155 | 移す | 未着手 |
| `src/graph/index.ts` | 20 | 移す | 未着手 |
| `src/graph/kuzu.ts` | 475 | 判断B | — |
| `src/graph/override-dispatch.ts` | 94 | 移す | 未着手 |
| `src/graph/query.ts` | 127 | 移す | 未着手 |
| `src/graph/reference-evidence.ts` | 62 | 移す | 未着手 |
| `src/graph/reference-syntax.ts` | 185 | 移す | 未着手 |
| `src/graph/symbol-lookup.ts` | 221 | 移す | 参考 (限られた入力だけ) |
| `src/graph/traverse.ts` | 103 | 移す | 未着手 |
| `src/graph/type-resolve.ts` | 285 | 移す | 参考 (継承の調べだけ) |
| `src/graph/view-projection.ts` | 152 | 移す | 未着手 |
| `src/project/analysis-queue.ts` | 123 | 移す | 未着手 |
| `src/project/cache.ts` | 373 | 移す | 未着手 |
| `src/project/config-paths.ts` | 89 | 移す | 未着手 |
| `src/project/contracts/fingerprint-source-extensions.contract.ts` | 10 | 移す | 未着手 |
| `src/project/contracts/runtime.ts` | 1 | 移す | 未着手 |
| `src/project/file-cache.ts` | 182 | 移す | 未着手 |
| `src/project/fingerprint.ts` | 142 | 移す | 未着手 |
| `src/project/index.ts` | 21 | re-export | — |
| `src/project/manager.ts` | 610 | 移す | 未着手 |
| `src/project/pending-work.ts` | 18 | 移す | 未着手 |
| `src/project/profile.ts` | 99 | 移す | 未着手 |
| `src/project/registry.ts` | 160 | 移す | 参考 (読み取りだけ) |
| `src/project/spec-detect.ts` | 88 | 移す | 未着手 |
| `src/project/store.ts` | 101 | 移す | 未着手 |
| `src/project/types.ts` | 61 | 移す | 未着手 |

## 担当 06: spec・コード検査・ドメインの核

| ファイル | 行 | 扱い | dots の実装 |
|---|---|---|---|
| `src/adapters/code-check-cli.ts` | 137 | 移す | 未着手 |
| `src/code-checks/cognitive-complexity.ts` | 116 | 移す | 未着手 |
| `src/code-checks/config.ts` | 121 | 移す | 未着手 |
| `src/code-checks/families.ts` | 33 | 移す | 未着手 |
| `src/code-checks/format.ts` | 19 | 移す | 未着手 |
| `src/code-checks/locals.ts` | 116 | 移す | 未着手 |
| `src/code-checks/rules/comment.ts` | 171 | 移す | 未着手 |
| `src/code-checks/rules/complexity.ts` | 59 | 移す | 未着手 |
| `src/code-checks/rules/declaration.ts` | 101 | 移す | 未着手 |
| `src/code-checks/rules/memory.ts` | 226 | 移す | 未着手 |
| `src/code-checks/rules/obfuscation.ts` | 149 | 移す | 未着手 |
| `src/code-checks/rules/placement.ts` | 94 | 移す | 未着手 |
| `src/code-checks/run.ts` | 88 | 移す | 未着手 |
| `src/code-checks/syntax.ts` | 123 | 移す | 未着手 |
| `src/code-checks/types.ts` | 112 | 移す | 未着手 |
| `src/domains/assignment.ts` | 23 | 移す | 未着手 |
| `src/domains/cache.ts` | 51 | 移す | 未着手 |
| `src/domains/card.ts` | 178 | 移す | 参考 (鍵の計算と読み取りだけ) |
| `src/domains/compile.ts` | 55 | 移す | 未着手 |
| `src/domains/detect.ts` | 270 | 移す | 未着手 |
| `src/domains/engine.ts` | 299 | 移す | 未着手 |
| `src/domains/index.ts` | 107 | re-export | — |
| `src/domains/matcher.ts` | 170 | 移す | 未着手 |
| `src/domains/ontology.ts` | 526 | 移す | 未着手 |
| `src/domains/predicate.ts` | 90 | 移す | 参考 (決まった形の式だけ) |
| `src/domains/presets.ts` | 202 | 移す | 未着手 |
| `src/domains/regex-source.ts` | 62 | 移す | 未着手 |
| `src/domains/spec-links.ts` | 46 | 移す | 未着手 |
| `src/domains/template.ts` | 284 | 移す | 未着手 |
| `src/domains/warnings.ts` | 127 | 移す | 未着手 |
| `src/knowledge/identity.ts` | 126 | 移す | 未着手 |
| `src/knowledge/okf-parser.ts` | 385 | 移す | 未着手 |
| `src/knowledge/write-root.ts` | 53 | 移す | 未着手 |
| `src/spec-review/format.ts` | 33 | 移す | 未着手 |
| `src/spec-review/index.ts` | 9 | 移す | 未着手 |
| `src/spec-review/review.ts` | 285 | 移す | 未着手 |
| `src/spec/cache.ts` | 95 | 移す | 未着手 |
| `src/spec/embed-cache.ts` | 40 | 移す | 未着手 |
| `src/spec/explicit.ts` | 173 | 移す | 未着手 |
| `src/spec/harden.ts` | 120 | 移す | 未着手 |
| `src/spec/index.ts` | 13 | re-export | — |
| `src/spec/link-store.ts` | 59 | 判断G | — |
| `src/spec/parse.ts` | 69 | 移す | 未着手 |
| `src/spec/persist.ts` | 78 | 移す | 未着手 |
| `src/spec/ratify.ts` | 81 | 移す | 未着手 |
| `src/spec/semantic.ts` | 110 | 移す | 未着手 |
| `src/spec/stability.ts` | 163 | 移す | 未着手 |
| `src/spec/structural.ts` | 166 | 移す | 未着手 |

## 担当 07: 構造と検索

| ファイル | 行 | 扱い | dots の実装 |
|---|---|---|---|
| `src/adapters/entrypoints-cli.ts` | 184 | 移す | 未着手 |
| `src/adapters/web/entrypoint-vis.ts` | 168 | 移す | 未着手 |
| `src/adapters/web/export.ts` | 330 | 移す | 未着手 |
| `src/adapters/web/vis-data.ts` | 377 | 移す | 未着手 |
| `src/dynamic/build-strategy.ts` | 33 | 判断G | — |
| `src/dynamic/index.ts` | 21 | re-export | — |
| `src/dynamic/inject-cpp.ts` | 188 | 移す | 未着手 |
| `src/dynamic/inject-csharp.ts` | 40 | 移す | 未着手 |
| `src/dynamic/phase/classify.ts` | 103 | 判断G | — |
| `src/dynamic/phase/discover.ts` | 132 | 判断G | — |
| `src/dynamic/phase/fsm.ts` | 77 | 判断G | — |
| `src/dynamic/phase/index.ts` | 14 | re-export | — |
| `src/dynamic/phase/label.ts` | 126 | 判断G | — |
| `src/dynamic/phase/signature.ts` | 87 | 移す | 未着手 |
| `src/dynamic/protocol.ts` | 30 | 移す | 未着手 |
| `src/dynamic/record/ingest.ts` | 91 | 移す | 未着手 |
| `src/dynamic/ringbuffer.ts` | 104 | 移す | 未着手 |
| `src/dynamic/skeleton.ts` | 50 | 判断G | — |
| `src/dynamic/stitch.ts` | 66 | 移す | 未着手 |
| `src/dynamic/transport.ts` | 58 | 判断G | — |
| `src/dynamic/viz/active.ts` | 44 | 移す | 未着手 |
| `src/dynamic/viz/index.ts` | 3 | re-export | — |
| `src/dynamic/viz/timeline.ts` | 59 | 移す | 未着手 |
| `src/dynamic/viz/trace-source.ts` | 81 | 移す | 未着手 |
| `src/dynamic/viz/where.ts` | 76 | 移す | 未着手 |
| `src/entrypoints/coloring.ts` | 58 | 移す | 未着手 |
| `src/entrypoints/config.ts` | 203 | 移す | 未着手 |
| `src/entrypoints/context.ts` | 76 | 移す | 未着手 |
| `src/entrypoints/derive.ts` | 193 | 移す | 未着手 |
| `src/entrypoints/detect.ts` | 128 | 移す | 未着手 |
| `src/entrypoints/detectors/cli-command.ts` | 48 | 移す | 未着手 |
| `src/entrypoints/detectors/event-handler.ts` | 59 | 移す | 未着手 |
| `src/entrypoints/detectors/explicit.ts` | 80 | 移す | 未着手 |
| `src/entrypoints/detectors/framework-lifecycle.ts` | 43 | 移す | 未着手 |
| `src/entrypoints/detectors/http-route.ts` | 69 | 移す | 未着手 |
| `src/entrypoints/detectors/index.ts` | 42 | 移す | 未着手 |
| `src/entrypoints/detectors/process-main.ts` | 65 | 移す | 未着手 |
| `src/entrypoints/detectors/scan.ts` | 51 | 移す | 未着手 |
| `src/entrypoints/detectors/scheduled.ts` | 41 | 移す | 未着手 |
| `src/entrypoints/detectors/screen.ts` | 35 | 移す | 未着手 |
| `src/entrypoints/detectors/types.ts` | 36 | 移す | 未着手 |
| `src/entrypoints/index.ts` | 23 | 移す | 未着手 |
| `src/entrypoints/symbols.ts` | 83 | 移す | 未着手 |
| `src/entrypoints/types.ts` | 178 | 移す | 未着手 |
| `src/frameworks/unity/lifecycle.ts` | 204 | 移す | 未着手 |
| `src/integral/agent.ts` | 131 | 移す | 未着手 |
| `src/integral/cache.ts` | 51 | 移す | 未着手 |
| `src/integral/index.ts` | 41 | re-export | — |
| `src/integral/resolve.ts` | 121 | 移す | 未着手 |
| `src/integral/run.ts` | 80 | 移す | 未着手 |
| `src/integral/scene.ts` | 106 | 移す | 未着手 |
| `src/integral/search.ts` | 355 | 移す | 未着手 |
| `src/integral/types.ts` | 171 | 移す | 未着手 |
| `src/modules/build.ts` | 229 | 移す | 未着手 |
| `src/modules/cohesion.ts` | 160 | 移す | 未着手 |
| `src/modules/evaluate.ts` | 37 | 移す | 未着手 |
| `src/modules/index.ts` | 23 | 移す | 未着手 |
| `src/modules/types.ts` | 70 | 移す | 未着手 |
| `src/patterns/detect.ts` | 501 | 移す | 未着手 |
| `src/screens/detect.ts` | 520 | 移す | 未着手 |
| `src/screens/index.ts` | 9 | 移す | 未着手 |
| `src/screens/types.ts` | 79 | 移す | 未着手 |

## 担当 08: knowledge・シーン・ドメインの編集

| ファイル | 行 | 扱い | dots の実装 |
|---|---|---|---|
| `src/domains/authoring/draft.ts` | 207 | 移す | 未着手 |
| `src/domains/authoring/index.ts` | 37 | 移す | 未着手 |
| `src/domains/authoring/reconcile.ts` | 94 | 移す | 未着手 |
| `src/domains/authoring/store.ts` | 269 | 移す | 未着手 |
| `src/domains/authoring/types.ts` | 83 | 移す | 未着手 |
| `src/domains/program/classify.ts` | 30 | 移す | 未着手 |
| `src/domains/program/config.ts` | 67 | 移す | 未着手 |
| `src/domains/program/deps.ts` | 24 | 移す | 未着手 |
| `src/domains/program/derive.ts` | 51 | 移す | 未着手 |
| `src/domains/program/diagnose.ts` | 183 | 移す | 未着手 |
| `src/domains/program/index.ts` | 12 | 移す | 未着手 |
| `src/domains/program/layer-paths.ts` | 40 | 移す | 未着手 |
| `src/domains/program/layer-policy.ts` | 156 | 移す | 未着手 |
| `src/domains/program/types.ts` | 54 | 移す | 未着手 |
| `src/domains/workflow/apply-approved.ts` | 256 | 移す | 未着手 |
| `src/domains/workflow/file-rollback.ts` | 80 | 移す | 未着手 |
| `src/domains/workflow/gate-a-approval.ts` | 302 | 移す | 未着手 |
| `src/domains/workflow/gate-state.ts` | 108 | 移す | 未着手 |
| `src/domains/workflow/index.ts` | 49 | 移す | 未着手 |
| `src/domains/workflow/keyed-mutex.ts` | 40 | 移す | 未着手 |
| `src/domains/workflow/orphan-proposals.ts` | 300 | 移す | 未着手 |
| `src/domains/workflow/spec-store.ts` | 153 | 移す | 未着手 |
| `src/knowledge/application/domain-application.ts` | 148 | 移す | 未着手 |
| `src/knowledge/application/entrypoint-application.ts` | 68 | 移す | 未着手 |
| `src/knowledge/application/index.ts` | 6 | 移す | 未着手 |
| `src/knowledge/application/manager-port.ts` | 18 | 移す | 未着手 |
| `src/knowledge/application/port.ts` | 9 | 移す | 未着手 |
| `src/knowledge/application/scene-application.ts` | 37 | 移す | 未着手 |
| `src/knowledge/application/service.ts` | 65 | 移す | 未着手 |
| `src/knowledge/artifact-writer.ts` | 197 | 移す | 未着手 |
| `src/knowledge/canonical-json.ts` | 27 | 移す | 未着手 |
| `src/knowledge/code-symbol.ts` | 52 | 移す | 未着手 |
| `src/knowledge/compatibility.ts` | 35 | 判断G | — |
| `src/knowledge/domain-correspondence/derive.ts` | 168 | 移す | 未着手 |
| `src/knowledge/domain-correspondence/index.ts` | 10 | re-export | — |
| `src/knowledge/domain-correspondence/types.ts` | 61 | 移す | 未着手 |
| `src/knowledge/domain/assignments.ts` | 57 | 移す | 未着手 |
| `src/knowledge/domain/code-gaps.ts` | 77 | 判断G | — |
| `src/knowledge/domain/domain-okf.ts` | 43 | 移す | 未着手 |
| `src/knowledge/domain/drift.ts` | 100 | 移す | 未着手 |
| `src/knowledge/domain/gate-a.ts` | 187 | 移す | 未着手 |
| `src/knowledge/domain/gate-b.ts` | 152 | 移す | 未着手 |
| `src/knowledge/domain/gate-c.ts` | 107 | 移す | 未着手 |
| `src/knowledge/domain/hierarchy.ts` | 36 | 移す | 未着手 |
| `src/knowledge/domain/index.ts` | 16 | re-export | — |
| `src/knowledge/domain/organization-view.ts` | 93 | 移す | 未着手 |
| `src/knowledge/domain/relation-approval.ts` | 179 | 判断G | — |
| `src/knowledge/domain/relation-candidates.ts` | 80 | 判断G | — |
| `src/knowledge/domain/relation-llm.ts` | 175 | 判断G | — |
| `src/knowledge/domain/relation-types.ts` | 70 | 移す | 未着手 |
| `src/knowledge/domain/review-notes.ts` | 118 | 移す | 未着手 |
| `src/knowledge/domain/spec-proposals.ts` | 90 | 移す | 未着手 |
| `src/knowledge/domain/types.ts` | 147 | 移す | 未着手 |
| `src/knowledge/domain/ux-critical.ts` | 146 | 移す | 未着手 |
| `src/knowledge/entrypoint/derive.ts` | 116 | 移す | 未着手 |
| `src/knowledge/entrypoint/index.ts` | 12 | re-export | — |
| `src/knowledge/entrypoint/project-reader.ts` | 109 | 移す | 未着手 |
| `src/knowledge/entrypoint/projection.ts` | 39 | 移す | 未着手 |
| `src/knowledge/entrypoint/sync.ts` | 134 | 移す | 未着手 |
| `src/knowledge/entrypoint/types.ts` | 37 | 移す | 未着手 |
| `src/knowledge/index.ts` | 19 | re-export | — |
| `src/knowledge/kuzu-projection.ts` | 88 | 判断B | — |
| `src/knowledge/log.ts` | 257 | 移す | 参考 (合成した記録だけ) |
| `src/knowledge/migration/apply.ts` | 132 | 移す | 未着手 |
| `src/knowledge/migration/index.ts` | 4 | 移す | 未着手 |
| `src/knowledge/migration/inventory.ts` | 187 | 移す | 未着手 |
| `src/knowledge/migration/plan.ts` | 158 | 移す | 参考 (合成した記録だけ) |
| `src/knowledge/migration/types.ts` | 50 | 移す | 未着手 |
| `src/knowledge/program-domain/derive.ts` | 25 | 判断G | — |
| `src/knowledge/program-domain/index.ts` | 4 | re-export | — |
| `src/knowledge/program-domain/projection.ts` | 9 | 判断G | — |
| `src/knowledge/program-domain/sync.ts` | 59 | 判断G | — |
| `src/knowledge/program-domain/types.ts` | 18 | 判断G | — |
| `src/knowledge/projection.ts` | 79 | 判断G | — |
| `src/knowledge/proposal-store.ts` | 38 | 判断G | — |
| `src/knowledge/quality/fixtures.ts` | 17 | 判断G | — |
| `src/knowledge/quality/index.ts` | 3 | re-export | — |
| `src/knowledge/quality/metrics.ts` | 38 | 判断G | — |
| `src/knowledge/quality/types.ts` | 25 | 判断G | — |
| `src/knowledge/refactoring-tasks.ts` | 80 | 移す | 未着手 |
| `src/knowledge/scene/derive.ts` | 390 | 移す | 参考 (合成した記録だけ) |
| `src/knowledge/scene/index.ts` | 8 | 移す | 未着手 |
| `src/knowledge/scene/inventory.ts` | 194 | 移す | 参考 (合成した記録だけ) |
| `src/knowledge/scene/observations.ts` | 43 | 判断G | — |
| `src/knowledge/scene/project-reader.ts` | 65 | 移す | 参考 (合成した記録だけ) |
| `src/knowledge/scene/projection.ts` | 96 | 移す | 未着手 |
| `src/knowledge/scene/reader.ts` | 90 | 移す | 未着手 |
| `src/knowledge/scene/sync.ts` | 115 | 移す | 参考 (合成した記録だけ) |
| `src/knowledge/scene/types.ts` | 101 | 移す | 未着手 |
| `src/knowledge/types.ts` | 155 | 移す | 未着手 |
| `src/scenes/canonical.ts` | 13 | 移す | 未着手 |
| `src/scenes/derive.ts` | 170 | 移す | 未着手 |
| `src/scenes/from-screens.ts` | 54 | 移す | 未着手 |
| `src/scenes/store.ts` | 65 | 移す | 未着手 |

## 担当 09: supply・verify・review

| ファイル | 行 | 扱い | dots の実装 |
|---|---|---|---|
| `src/adapters/plan-cli.ts` | 159 | 移す | 未着手 |
| `src/branch/diff.ts` | 268 | 移す | 未着手 |
| `src/branch/git.ts` | 248 | 移す | 未着手 |
| `src/providers/anthropic-llm.ts` | 115 | 移す | 未着手 |
| `src/providers/claude-cli-llm.ts` | 213 | 移す | 未着手 |
| `src/providers/concordia-cost.ts` | 51 | 移す | 未着手 |
| `src/providers/contracts/anthropic-model.contract.ts` | 7 | 移す | 未着手 |
| `src/providers/contracts/runtime.ts` | 1 | 移す | 未着手 |
| `src/providers/hash-embedder.ts` | 44 | 移す | 未着手 |
| `src/providers/index.ts` | 172 | 移す | 未着手 |
| `src/providers/openai-embedder.ts` | 65 | 移す | 未着手 |
| `src/providers/types.ts` | 69 | 移す | 未着手 |
| `src/review/baseline.ts` | 115 | 移す | 未着手 |
| `src/review/boundary.ts` | 152 | 移す | 未着手 |
| `src/review/build.ts` | 343 | 移す | 未着手 |
| `src/review/complexity-snapshot.ts` | 73 | 移す | 未着手 |
| `src/review/declared-entrypoints.ts` | 63 | 移す | 未着手 |
| `src/review/domain-review-by-layer.ts` | 205 | 移す | 未着手 |
| `src/review/domain-review-format.ts` | 99 | 移す | 未着手 |
| `src/review/domain-review.ts` | 325 | 移す | 未着手 |
| `src/review/dual-layer-gate.ts` | 112 | 移す | 未着手 |
| `src/review/format.ts` | 80 | 移す | 未着手 |
| `src/review/index.ts` | 50 | 移す | 未着手 |
| `src/review/pr-diff.ts` | 214 | 移す | 参考 (必ず終了コード 2) |
| `src/review/quality-scores.ts` | 51 | 移す | 未着手 |
| `src/review/refactoring-opportunities.ts` | 52 | 移す | 未着手 |
| `src/review/refactoring-proposals.ts` | 53 | 移す | 未着手 |
| `src/supply/bundle.ts` | 195 | 移す | 未着手 |
| `src/supply/cache.ts` | 44 | 移す | 未着手 |
| `src/supply/detectors.ts` | 229 | 移す | 未着手 |
| `src/supply/gates/convention_drift.ts` | 127 | 移す | 未着手 |
| `src/supply/gates/coupling_delta.ts` | 99 | 移す | 未着手 |
| `src/supply/gates/duplication.ts` | 93 | 移す | 参考 (cosine の計算) |
| `src/supply/gates/index.ts` | 11 | re-export | — |
| `src/supply/gates/plan_conformance.ts` | 72 | 移す | 未着手 |
| `src/supply/gates/rule_conformance.ts` | 62 | 移す | 未着手 |
| `src/supply/gates/spec_linkage.ts` | 149 | 移す | 未着手 |
| `src/supply/gates/types.ts` | 89 | 移す | 未着手 |
| `src/supply/hotspots.ts` | 75 | 移す | 未着手 |
| `src/supply/index.ts` | 83 | re-export | — |
| `src/supply/katakana-latin.ts` | 78 | 移す | 未着手 |
| `src/supply/landing.ts` | 195 | 移す | 未着手 |
| `src/supply/metrics.ts` | 240 | 移す | 未着手 |
| `src/supply/plan/build.ts` | 245 | 移す | 未着手 |
| `src/supply/plan/collect.ts` | 107 | 移す | 未着手 |
| `src/supply/plan/conformance.ts` | 143 | 移す | 未着手 |
| `src/supply/plan/data-defs.ts` | 129 | 移す | 未着手 |
| `src/supply/plan/decompose-fallback.ts` | 113 | 移す | 未着手 |
| `src/supply/plan/decompose-llm.ts` | 247 | 移す | 未着手 |
| `src/supply/plan/duplicates.ts` | 102 | 移す | 未着手 |
| `src/supply/plan/exemplar.ts` | 127 | 移す | 未着手 |
| `src/supply/plan/format-okf.ts` | 131 | 移す | 未着手 |
| `src/supply/plan/format.ts` | 98 | 移す | 未着手 |
| `src/supply/plan/hints.ts` | 118 | 移す | 未着手 |
| `src/supply/plan/index.ts` | 68 | 移す | 未着手 |
| `src/supply/plan/layer-warnings.ts` | 105 | 移す | 未着手 |
| `src/supply/plan/public-api.ts` | 82 | 移す | 未着手 |
| `src/supply/plan/store.ts` | 240 | 移す | 未着手 |
| `src/supply/plan/types.ts` | 166 | 移す | 未着手 |
| `src/supply/plan/ux-critical-bridge.ts` | 96 | 移す | 未着手 |
| `src/supply/relevance.ts` | 119 | 移す | 未着手 |
| `src/supply/thresholds.ts` | 90 | 移す | 未着手 |
| `src/supply/verify-inputs.ts` | 88 | 移す | 未着手 |
| `src/supply/verify.ts` | 91 | 移す | 未着手 |

## 担当 10: Web サーバー

| ファイル | 行 | 扱い | dots の実装 |
|---|---|---|---|
| `src/adapters/web/auth.ts` | 101 | 移す | 未着手 |
| `src/adapters/web/context.ts` | 103 | 移す | 未着手 |
| `src/adapters/web/discord-attachment.ts` | 238 | 移す | 未着手 |
| `src/adapters/web/domain-organization-page.ts` | 50 | 移す | 未着手 |
| `src/adapters/web/idle.ts` | 37 | 移す | 未着手 |
| `src/adapters/web/public/deeplink-logic.d.ts` | 24 | ブラウザ用の型 | — |
| `src/adapters/web/public/domain-view-logic.d.ts` | 65 | ブラウザ用の型 | — |
| `src/adapters/web/public/source-view-logic.d.ts` | 53 | ブラウザ用の型 | — |
| `src/adapters/web/public/web-views-logic.d.ts` | 46 | ブラウザ用の型 | — |
| `src/adapters/web/request-usage.ts` | 27 | 移す | 未着手 |
| `src/adapters/web/routes/adjust.ts` | 48 | 移す | 未着手 |
| `src/adapters/web/routes/analysis.ts` | 156 | 移す | 未着手 |
| `src/adapters/web/routes/branch.ts` | 52 | 移す | 未着手 |
| `src/adapters/web/routes/cache.ts` | 47 | 移す | 未着手 |
| `src/adapters/web/routes/cost.ts` | 86 | 移す | 未着手 |
| `src/adapters/web/routes/domain-map.ts` | 95 | 移す | 未着手 |
| `src/adapters/web/routes/domain-organization.ts` | 115 | 移す | 未着手 |
| `src/adapters/web/routes/domain-view.ts` | 49 | 移す | 未着手 |
| `src/adapters/web/routes/flow.ts` | 936 | 移す | 未着手 |
| `src/adapters/web/routes/focused-testing-input.ts` | 92 | 移す | 未着手 |
| `src/adapters/web/routes/harness.ts` | 87 | 移す | 未着手 |
| `src/adapters/web/routes/integral.ts` | 141 | 移す | 未着手 |
| `src/adapters/web/routes/patterns.ts` | 30 | 移す | 未着手 |
| `src/adapters/web/routes/plan.ts` | 133 | 移す | 未着手 |
| `src/adapters/web/routes/projects.ts` | 186 | 移す | 未着手 |
| `src/adapters/web/routes/refactoring-tasks.ts` | 38 | 移す | 未着手 |
| `src/adapters/web/routes/screens.ts` | 79 | 移す | 未着手 |
| `src/adapters/web/routes/source-view.ts` | 151 | 移す | 未着手 |
| `src/adapters/web/routes/spec-links.ts` | 106 | 移す | 未着手 |
| `src/adapters/web/routes/test-suggestions.ts` | 249 | 移す | 未着手 |
| `src/adapters/web/routes/ux-critical-policies.ts` | 62 | 移す | 未着手 |
| `src/adapters/web/routes/web-cache.ts` | 325 | 移す | 未着手 |
| `src/adapters/web/scene-knowledge-page.ts` | 21 | 移す | 未着手 |
| `src/adapters/web/server.ts` | 536 | 移す | 未着手 |
| `src/adapters/web/source-view-candidates.ts` | 59 | 移す | 未着手 |
| `src/adapters/web/source-view-content.ts` | 149 | 移す | 未着手 |
| `src/adapters/web/source-view-launch.ts` | 115 | 移す | 未着手 |
| `src/adapters/web/source-view-request.ts` | 70 | 移す | 未着手 |
| `src/adapters/web/source-view-target.ts` | 141 | 移す | 未着手 |
