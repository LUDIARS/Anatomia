# feature: 静的解析（解剖 → Merkle DAG → コードグラフ）

## 目的

リポジトリのソースを「機構」へ解剖し、決定的にハッシュ化した Merkle DAG とその上の
コードグラフ（KG）を組む。これが Anatomia の全機能（ドメイン検出 / spec linkage / verify /
context 供給）の土台になる。

## 振る舞い（入力 → 処理 → 出力）

入口は `analyze(repoPath, options?)`（`src/core.ts`）。`AnalysisContext` を返す。
パイプライン（DESIGN の G1→G5）：

```
.c/.cc/.cpp/.cxx/.h/.hh/.hpp/.hxx/.cs/.js/.jsx/.mjs/.cjs/.ts/.tsx/.mts/.cts を再帰収集
  （node_modules / dist / .git、および *.d.ts / *.d.mts / *.d.cts は除外）
  → parse（tree-sitter, WASM はグローバルキャッシュ）
  → extractFunctions（関数抽出 + enclosingType / params）/ extractTypeDecls（class/基底）
  → normalize（body 正規化）
  → assignAnchorId（Anchor ID 付与 = body 正規化 + signature のハッシュ）
  → buildFileNode / FileNode Merkle（→ data/merkle-dag.md）
  → extractEdgeInfo → buildGraph → InMemoryCodeGraph（KG）
  → 【G3】detectDomains（→ feature/domain-detection.md）
  → 【G4】spec linking（→ feature/spec-linkage.md）
```

`AnalysisContext` の主フィールド：`repoPath / graph / files / functions /
specClauses? / links? / domains? / skipped?`。

## 呼び出し辺の解決（calls edge resolution）

Anatomia は呼び出しを **名前** で解決する（型推論器は持たない）。同名メソッドが
複数層に再定義される汎用 virtual アクセサ（`alive()` / `position()` / `tick()`）は、
素朴に名前一致させると全定義へ辺を張り、偽の「spine を上に呼ぶ」違反を量産する。
そこで解決は次の優先順で行う（`src/graph/build.ts` + `src/graph/type-resolve.ts`）：

1. **型認識（type-aware）** — receiver チェーン（`recv.method()` の `recv`、`w.spawner` のような
   連鎖も可）の静的型が決まる場合：
   - チェーン先頭は **パラメータ / ローカル変数 / range-for ループ変数 / `this`**、無ければ
     **囲みクラスのデータメンバ**から型付け。以降の各リンクは走行中の型のデータメンバで辿る
     （`w.spawner` → `World.spawner` = `EnemySpawner`）。
   - ローカルは明示型に加え **`auto x = recv.method()` を呼び先の戻り型から型付け**（小さな
     fixpoint で local 間依存も解決）。range-for ループ変数は、明示要素型 / コンテナ変数の要素型 /
     **`for (auto* e : recv.method())` の戻り要素型** から型付け（`vector<Enemy*>` → `Enemy`）。
   - 囲みクラスは in-class 定義だけでなく **`Class::method` の out-of-line 定義のスコープ**からも取る。
   - 型 T が **解析対象の既知クラス**なら、`method` を **T とその基底クラス階層** に限定して解決。
     階層に本体が無い場合（純粋仮想 interface 越し＝呼び出し側の層が所有する抽象への依存逆転）は、
     全 override へ fan-out せず **辺を落とす**（「combat が `IDamageReceiver&` 越しに `alive()`」型の根治）。
   - 型 T が決まったが **リポ外のクラス**（`std::unordered_set` 等）なら外部メソッドなので
     **辺を落とす**（同名のリポ関数への locality 誤接続＝`hit_.count` → 無関係な `count()` を防ぐ）。
2. **locality** — 非修飾呼び出し、または receiver の型が決められないとき：同一ファイル →
   同一ディレクトリの候補を優先する（`localityResolve`）。

トレードオフ（locality と同じ思想）：型認識で辺を落とすと、真の virtual dispatch 辺が
コールグラフから欠ける。建築リンタは「偽陽性を減らす（信頼）」を「コールグラフの網羅」より
優先するため許容する。

落とした辺は黙殺せず **`CodeGraph.unresolved`（`UnresolvedCall[]`、ソート済み・重複排除）**
に理由付きで記録する（reason = `abstract-no-impl` / `external-type` / `unresolved-receiver` /
`no-local-candidate`）。`augmentGraph` の diff オーバーレイでも同様に記録される。
CLI `export-graph` の出力（HTML 内 DATA + 件数サマリ）に含まれる。

**限界**：receiver チェーンは 変数 / `this` / データメンバ / `auto`=call結果 / range-for ループ変数の
連鎖のみ型付けする。オーバーロード解決・テンプレ実体化・ADL は行わない（C++ 意味解析が要るものは
未対応、必要なら clangd バックエンドが別案）。型/フィールド/戻り型は本体ハッシュには畳み込まない
（`TypeDecl` は Merkle 非対象）。落とした辺は `CodeGraph.unresolved` に理由付きで残るため監査可能。
動的トレースの観測事実で復活させる設計は [dynamic-edge-recovery.md](./dynamic-edge-recovery.md) を参照。

### Script receiver typing

JavaScript / TypeScript は型を宣言より **構築** で述べることが多い。C++/C# と同じ
type-aware 解決に載せるため、抽出時に次の事実を記録する
（`src/dag/script-types.ts`、消費は `src/graph/type-resolve.ts`）。

| 書き方 | 記録する事実 |
|---|---|
| `class A extends B implements I` | `TypeDecl.bases = [B, I]`（`class_heritage`） |
| `this.x = new C()` / `x = new C()` フィールド | フィールド `x : C` |
| `this.x = factory()` / `x: T` 注釈 | フィールド `x`（`initCall = factory` は戻り型で後から型付け / 注釈は `T`） |
| `function f(p: T)` / `constructor(private p: T)` | 引数 `p : T`（parameter property はフィールドにもなる） |
| factory `f` がオブジェクトリテラル（または `Object.freeze` で包んだもの）を直接返す | `f` の戻り型と、そのリテラル内メソッドの囲み型を合成型 `f()` にする |
| `get name() {}` | getter（`accessor = "get"`） |
| `const d = factory()` | 自由関数の戻り型から `d` を型付け（同名で戻り型が割れる場合は型付けしない） |

不変条件:

- 合成型 `f()` は括弧を含むため宣言型と衝突しない。`return { … }` / `return Object.freeze({ … })`
  の **直接返却** だけを対象にし、変数経由で返すオブジェクトは追わない（推測しない）。
- 同じフィールドに異なる型が代入される場合はそのフィールドを記録しない。受け手の型が
  本当に不明なのに片方を選ぶと、別クラスへ辺を張るため。
- プロパティ参照（`this.game.question`）は、受け手の型が決まり、その型（または基底）が同名の
  getter を持つときだけ calls 辺にする。型不明の参照から同名関数へは辺を張らない。

### Override dispatch evidence

基底型越しの呼び出し（`this.active.onBody(…)`）は、見えている基底メソッドへ解決し、
サブクラスの override へは fan-out しない（上記トレードオフ）。その結果、scene manager が
配送するライフサイクル（`init` / `enter` / `frame` / `onBody` …）の override が「静的呼び出し元
なし」になっていた。

`src/graph/override-dispatch.ts` は **call 辺を追加せず**、override ごとに実行時に到達しうる根拠を
記録する（`DispatchEvidence`）。強い順に:

1. `base-call` — 解決済みの calls 辺が、override している基底メソッドへ届いている。
2. `abstract-call` — 受け手の静的型（そのクラス自身を除く祖先・実装 interface）に本体が無く
   `abstract-no-impl` で落とした呼び出しがある（依存逆転・DI 越しの呼び出し）。
3. `unresolved-call` — 同名のメンバ呼び出しがあるが受け手の型が決まらない。基底の契約を実装する
   override に限って採用する、最も弱い根拠。

何も override しないメソッドは根拠を得ないため、本当に使われていない補助関数は orphan に残る。
根拠は推定であり、call 辺・fan-in としては数えない。

## 言語判定

拡張子の定義は `src/fs/source-extensions.ts` に置く。`langFor` は
`.c / .cc / .cpp / .cxx / .h / .hh / .hpp / .hxx` を C++ 文法（`cpp`）で読む。
`.cs` は `c_sharp`、`.tsx / .jsx` は `tsx`、`.ts / .js / .mjs / .cjs / .mts / .cts` は
`typescript` を使う。拡張子の照合時は大文字と小文字を区別しない。

関連タスク `actio:83079571-c395-4a11-b38e-11e8ecc3e105`

JS 系は TypeScript 文法で読む（TS は JS の上位互換なので同一グラマで足りる）。
宣言ファイル（`*.d.ts / *.d.mts / *.d.cts`）は実装を持たないので収集対象外。

## 決定性 / 耐障害性

- **Anchor ID** は意味が同じなら同一。これがキャッシュ命中（増分解析・LLM 蒸留）の土台。
- パース/抽出/正規化に失敗したファイルは **crash せず skip** し、理由付きで
  `AnalysisContext.skipped[]` に記録する（解析全体は止まらない）。
- ドメイン検出・spec linking の失敗も握りつぶし、その層が欠けた ctx を返す。

## 出力経路

- CLI `context` / `where` / `export-graph` / `verify`（→ interface/cli.md）
- MCP 7 ツール（→ interface/mcp.md）
- web サーバの解析系 API（→ interface/web.md）

## 関連

- TS/JSのconstructor・callback・module-level呼び出しは、call edgeとは別の
  [source reference evidence](./source-reference-evidence.md)として抽出する。

- データ: [data/merkle-dag.md](../data/merkle-dag.md)、[data/project-cache.md](../data/project-cache.md)
- 影響半径クエリ: `getImpactRadius(ctx, anchor)` = グラフの BFS 到達集合（MCP `anatomia.impact`）。
