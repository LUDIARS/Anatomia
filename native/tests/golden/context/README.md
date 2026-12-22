# Node 版の AnalysisContext を読む

リポのルートを作業ディレクトリとして、`analyze("native/tests/fixtures/<名前>")` にオプションを渡さずに実行した結果が `<名前>.json`。TypeScript の型は [AnalysisContext](../../../../src/core.ts)、[各ノード](../../../../src/types.ts)、[CodeGraph](../../../../src/graph/build.ts) を参照。読み込み側はこの JSON だけで解析後の処理をテストできる。

- `market.json` は正常な4言語の混在リポ。ファイル間の呼び出し、抽象型の未解決呼び出し、参照、ドメイン規則と違反、明示リンクを含む。
- `recovery.json` は4言語それぞれ5ファイルが構文エラーを持つ。Node 版が回復した木から関数と呼び出しを抽出した結果をそのまま保持する。

## 入力の復元と独立検査

解析入力38本と仕様・ドメイン定義4本は、元の相対パスに `.fixture` を付けてバイト列のまま格納する。たとえば `market/src/Cashier.cs` の実体は `market/src/Cashier.cs.fixture`。直接読む場合も言語判定・位置・Anchor ID の計算には元のパスを使う。構文エラーを持つ入力を実装の翻訳単位と混同しないよう、生成器は一時ディレクトリにのみ元のパスを復元する。

次の手順でリポの外に検査用のコピーを作れる。復元先は新規ディレクトリに限る。`SHA256SUMS` は移動前の `484f873c` の42ファイルから作成した。復元時に一覧と各バイト列を照合し、専用テストでも復元先を独立に列挙してその一覧のハッシュを検証する。

```sh
repo=$PWD
scratch=$(mktemp -d)
node scripts/native/analysis.mjs --restore "$scratch/repo"
(cd "$scratch/repo" && sha256sum --check "$repo/native/tests/fixtures/SHA256SUMS")
cut -c67- native/tests/fixtures/SHA256SUMS > "$scratch/paths"
node bin/anatomia.mjs code-check --repo "$scratch/repo" --files-from "$scratch/paths" --json --fail-on error
```

診断の比較には移動前と復元先で同じ相対パス・設定を使う。`code-check` は対象言語のファイルのみを検査する。C/C++ 入力は LLVM 19 の整形・静的検査でも元と同じ診断と終了値になることを確認する。意図した不正構文は修正しない。下記の専用テストは4言語の全入力を再解析し、各ファイルのエラー有無、欠落ノードと位置を含む全 AST 行、両リポの `analyze()` の結果を照合する。

## 格納形式

UTF-8 の JSON オブジェクト1個。改行は LF。キー・配列を並べ替えない。JS で `undefined` のプロパティは省略し、`null` はそのまま残す。

| フィールド | 読み込み方 |
|---|---|
| `repoPath` | 上記のリポルート相対パス。ファイル、位置、仕様、リンクに含まれるパスもこの接頭辞付き。I/O 時にリポルートから解決する。識別子の計算時にもこれを渡したので、絶対化してから再計算すると仕様 ID が変わりうる。 |
| `files`, `functions` | `FileNode[]` と全体の `FunctionNode[]`。ファイル内の関数も省かない。既定の解析で解放済みの `bodyAst` は無い。位置は0始まり、列は UTF-16 コード単位。 |
| `graph` | `ctx.graph.raw` を直接入れる。`nodes` は `[AnchorId, CodeNode]` の配列。`adjacency` と `reverseAdjacency` は `[AnchorId, Edge[]]` の配列。空の辺リストも保持する。 |
| `graph.edges`, `graph.unresolved`, `graph.referenceEvidence` | 辺、解決できなかった呼び出し、呼び出し以外の参照の配列。それぞれ独立に読む。 |
| `graph.typeRegistry` | [TypeRegistry](../../../../src/graph/type-resolve.ts) のデータ。`methods`, `fields`, `getters` は二重の Map、`bases` は Map、`known` は Set、`freeReturns` は値が Set の Map。全階層で Map は挿入順の `[[key,value],...]`、Set は挿入順の値の配列。 |
| `domains`, `policyResults`, `rules` | 意味ドメインとポリシーの検出結果、コンパイル済み規則の配列。所有関係は `domains` を使う。 |
| `specClauses`, `links`, `semanticLinked` | 仕様条項、リンク、埋め込みによるリンクを使用したか。外部プロバイダーは渡さない。 |
| `projectProfile`, `skipped` | プロジェクト分類と解析を省いたファイルの一覧。全体解析なので部分解析用の `partial` は無い。 |

## 構文木

`../ast/<名前>/<fixture 内の相対パス>.tsv` にルートから行きがけ順で全ノードを記録する。ヘッダーなし、1ノード1行、タブ区切り、LF。匿名トークン、コメント、欠落ノードを含む。

```text
depth  type  field  named  extra  missing  startIndex  endIndex  startRow:startColumn  endRow:endColumn
```

深さと位置は0始まり。終了位置は範囲の外側。開始・終了のオフセットと列は UTF-16 コード単位。field が無いときは `-`、フラグは `0` または `1`。`market/src/Cashier.cs` の先頭は UTF-8 BOM、改行は CRLF。読み込み時に両方とも残す。

## 再生成

Linux、Node 22、Git の履歴があるチェックアウトでリポのルートから実行する。`ref-mcp/snapshots.mjs` は v3 の読み書きも確認するため、過去の `33b49130b613f963fac9d3cd7b55e8c3f1668a1a:src/project/cache.ts` を blob の照合後に読み込む。

`ref-cache/domains-fixture.mjs` は01便1と [02の登録](../../../registration/02.md) を含むツリーが必要。`domains.golden` の各行のビット順は定義ファイル名順、各定義の `membership` 順。生成時に旧版の列とパスを抜き出し、従来の Node 出力の SHA-256 とも照合する。

| 登録状態 | 規則数 | パス数 | 追加した検査 |
|---|---:|---:|---|
| 旧版 | 92 | 472 | 元の全判定を維持 |
| 01便1 | 101 | 612 | 実在する28ファイルと誤一致候補112件 |
| 02登録後 | 102 | 647 | `scripts/native/` の7ファイルと誤一致候補28件 |

```sh
git submodule update --init
npm ci
npm run build
node scripts/native/regen.mjs
node scripts/native/regen.mjs --check
node --test scripts/native/test-regen.mjs
```

`--check` は作業ツリーに書き込まず、一時領域で Node 版から再生成する。各 `ref-*` の生成器は先に生成したファイルだけを読み、チェックイン済みの期待値を入力として使わない。`.data` は元の入力。比較対象は `.golden`, `.inc`, `.sources`, `.inputs`, `.invalid` と今回の AST・context・[JS](../js/README.md) の出力。差分・不足・余分な出力・生成中の失敗は終了コードが非ゼロになる。不要になった出力は自動削除しない。

最後のコマンドは `npm test` とは別に明示的に実行する。Node 組み込みのテストランナーで、生成済みの AST を親子関係と原文の位置から、グラフを辺の両方向から、正規表現の捕捉を一致範囲から読み戻す。
