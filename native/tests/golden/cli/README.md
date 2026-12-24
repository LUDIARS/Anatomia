# 入口の正解データ（02 便2）

Ubuntu 24.04 と Node 22 でリポジトリのルートから実行する。生成器はチェックイン済みの正解を実行時の入力にしない。既存の Node 版、固定した依存、元の fixture と外部応答の記録を使う。

```sh
git submodule update --init
npm ci
npm run build
node scripts/native/regen.mjs
node scripts/native/entry-inventory.mjs --write
node scripts/native/regen.mjs --check
node --test scripts/native/test-regen.mjs scripts/native/test-entry.mjs
```

通常の照合はビルド後の末尾2コマンドで行う。`--check` は各出力のバイトと台帳を照合する。台帳だけの照合には `node scripts/native/entry-inventory.mjs --check` を使う。生成結果の不足・余剰や未知の外部要求は失敗となる。

## 入力と正規化

- [entry-fixture.mjs](../../../../scripts/native/entry-fixture.mjs) が元の42入力をハッシュ照合して復元し、毎回新しい一時領域へ market をコピーする。仕様に OKF の固定 ID `spec:market/checkout` を加える。一時パスによって仮 ID が変わるのを避けるためである。明示的な入口は `^start$`。登録 ID は market。入力の原本には書き込まない。
- HOME、レジストリ、作業場所を分離し、呼び出し元の資格情報やプラグイン設定は渡さない。CLI と開発用スクリプトの作業場所は `<CASE>/market`。Web と MCP は `<CASE>` を基点に相対パス `market` を登録することでパスを含む fingerprint も比較する。
- 表示中の一時場所は `<CASE>`、実行元の checkout は `<ANATOMIA>`。実行日時、ジョブ ID の時刻部分と integral の経過時間は `<TIME>`。入力で固定した日付は保持する。標準出力・標準エラーは改行を含めた JSON 文字列である。
- [entry-replay.mjs](../../../../scripts/native/entry-replay.mjs) はテスト専用の合成応答集を使い、Anthropic SDK の HTTP 要求をプロセス内で受ける。応答の選択にはプロンプトの識別句を使い、未知の要求は外へ転送せず失敗として記録する。各 `responses` は再生した応答名の順序。実 LLM の応答や認証情報を収集しない。

## CLI と開発用スクリプト

[entry-cli.mjs](../../../../scripts/native/entry-cli.mjs) は実際の `bin/anatomia.mjs` を起動する。コマンドごとに通常・`--json`・不正引数の3件があり、`argv`、`stdin` と、`stdout`、`stderr`、`exitCode` を比較する。未知コマンドは `unknown.json`。Web はループバックの空きポートと短い自動終了を使う。引数不正時の Node のスタックを含めて照合するため、基準版は Node 22.22.0。マニフェストのない初期状態での `knowledge status` は再構築が必要なため終了コード1である。

[dev-cli.mjs](../../../../scripts/native/dev-cli.mjs) は従来のスクリプトを隔離先へコピーして起動する。対象ディレクトリは外から指定できない。`../02/dev-cli/<コマンド>/<ケース>/` に7ファイルずつ保存する。

| ファイル | 読み方 |
|---|---|
| input.json | 初期入力のパスと正規化後の SHA-256、環境変数のケース別設定、引数、録画応答名 |
| stdout.json、stderr.json、exitCode.json | 各出力と終了コード |
| created.json、updated.json、deleted.json | 初期状態からの作成・更新・削除。パスに対応して作成後、更新前後、削除前の内容を保持する。契約ログも含む |

`measure` の multiple では2つのルートと spec を渡す。defaults では Linux 上のコピー内に旧スクリプトのドライブ表記を相対パスとして用意する。`retune` は登録更新と反復上限到達の2通り。古いドメイン定義の削除も比較する。`self-analyze` はコピー内の src を自分の入力として解決する。

`self-analyze` の `input.json` は次の2つを区別する。

- `inputs` は market の20ファイル、入口設定、旧スクリプトの計22件。プロジェクト内では実ディレクトリだけをたどる。実行用の `dist` リンクは実行前後にビルド先と照合する。ほかのリンクがあれば停止する。
- `runtime` は実行時依存の記録。子プロセスだけに `NODE_V8_COVERAGE` を設定し、ビルド先から実際に読み込んだスクリプトを重複なく列挙する。直接 import する6本の存在を確認し、`dist` 相対パス順の `[パス, ファイルの SHA-256]` の配列を `JSON.stringify` した文字列の SHA-256、件数、`package-lock.json` の SHA-256 を保存する。V8 の記録は作業コピー外の一時領域で処理して破棄する。

## HTTP と MCP

[entry-http.mjs](../../../../scripts/native/entry-http.mjs) は Hono のアプリを 127.0.0.1 の一時ポートで動かす。[Web 応答](../web/routes.json) は `calls` 順に再生する。各行はメソッド、パステンプレート、具体的な URL、認証の有無、任意の body と、状態コード・内容種別・JSON または本文のバイト数と SHA-256 を持つ。解析・準備ジョブは完了後の状態を採取する。空の所属索引に対する応答を残し、続いて Node 版の索引作成器と書き込み処理を使って checkout のあるプログラムドメインを用意し、3つの map 経路を再度呼ぶ。認証なしの verify は別に確認する。

非 JSON の8件には静的ファイル6件（HTML 1件と JavaScript 5件）と、プロジェクト ID から生成する HTML 2件（`/domain-organization/:id` と `/scene-knowledge/:id`）が含まれる。どちらもバイト数と SHA-256 を照合する。

[entry-servers.mjs](../../../../scripts/native/entry-servers.mjs) はその登録とキャッシュを引き継いで `bin/anatomia-mcp.mjs` を起動する。[stdio.json](../mcp/stdio.json) は JSON-RPC の要求と応答の対を送信順に保持する。`notifications/initialized` は通知のため応答がない。ツール結果は `content[].text` を文字列のまま格納する。
