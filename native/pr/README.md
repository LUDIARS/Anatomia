# pr-review 入力の移植境界

d4e5e5c のローカル正本。Revisor feat/cpp-rewrite の実体はこの checkout にない。
依頼で確定した呼出しは pr-review --repo PATH --base REF --json。受信側の必須キー、
null 許容、終了値処理、project / review の実引数は未確認。外部取得しない。

- src/adapters/cli.ts 961–970,1118–1135 行。--project 禁止、一時解析のみ。
  src/branch/git.ts 96–128,166–180 行と diff.ts 179–265 行。明示 base と HEAD の
  merge-base 対作業ツリー（未追跡も含む）。HEAD 表示は短縮形。src/dag/diff.ts
  27–54 行の名前と署名原文で対応を取り、ID 差が変更。削除の出力 anchor は null。
- src/review/pr-diff.ts 46–86,116–216 行。供給側は temporary=true、generatedAt、
  diff（available、base、mergeBase、branch、head、generatedAt、files、anchors、summary）、
  domain（hasTargetDomain、targetDomains、unassignedAnchors、dualLayer）、
  quality（complexity、changedFunctions、changedOrphans、出現単位の functionComplexity、
  assessment、referenceEvidence）、architecture（verify、違反、循環、重複、結合、
  overlap、drift、孤立）、spec（changedFilesWithoutSpec、dualLayer）を扱う。
  型の optional と消費者の互換条件は別。欠測をゼロ・空配列にして返さない。
- src/review/dual-layer-gate.ts 49–51,74–115 行。変更 Anchor の構造的未分類と
  変更仕様条項の業務ドメイン未所属を別判定する。コードの業務未所属は情報のみ。
  依存更新限定の例外を一般化しない。完全なレポートに限り既定 advisory は
  wouldBlock でも終了0、--enforce-dual-layer-domain-gate はどちらか blocking で1。
  不完全ならモードを問わず本候補は終了2、stdout 空。1 を内部エラーに使わない。
- project は登録操作・一覧・キャッシュ解析、review は全体と baseline 操作
  （src/adapters/cli.ts 16–20,905,1036–1048 行）。どちらもこの候補では拒否。

## 今回の対象

信頼済みで変更のない合成 Linux リポジトリだけ。単純な SHA-1 Git 履歴の分岐、
同じルート直下の通常 .cpp 群と一意な自由関数に絞る。作業ツリーと index は
HEAD 一致を要求する。旧版の dirty / untracked、改名・ファイル増減、浅い履歴、
外部設定、未対応文法は保留。実 PR の checkout に使わない。差分計算は内部のみ。

## 再現と保留

既存の限定18ファイル版で build.sh を実行した信頼済み out（固定文法のオブジェクト
を含む）を指定し、候補ルートから bash native/pr/run.sh /absolute/path/to/out を実行。
新規依存の取得なし。実行時 PATH を /nonexistent にした合成試験。単独再現は
18ファイル差分を展開したディレクトリにこの差分だけを追加してもよい。Linux、
G++14 C++23、OpenSSL 3、/usr/bin/git、試験には Python 3 が必要。履歴は試験中に
生成するため SHA は実行ごとに変わる。実リポジトリを渡さない。

空の .git/config、通常ファイル16件以下、各64 KiB・32改行以下、既存 graph_unit
の各1〜4定義、単純な同一ファイル内呼出しのみが検討対象。複数 merge-base、
未知の呼出し、名前衝突、欠落は保留。署名変更は削除と追加として扱う。
src/dag/extract.ts 542–576 行と src/review/complexity-snapshot.ts 43–72 行に合わせ
自由関数自身の宣言文脈を含む key を使う。src/supply/metrics.ts 192,213 行と
src/review/pr-diff.ts 93–114 行に沿い、呼出し先の数+1 を集計。複雑度は
全体品質の一部。実測は2関数、平均1.5、最大2、スコア89。単体試験は
基準ブランチが先に進んだ履歴で ref と SHA の2通り。実 CLI 14件は全て拒否。
判定フラグの単体試験は違反件数が既知の場合の計算だけを検証した。

この隔離候補には report 出力がなく、常に終了2。実際の層定義・業務条項所有、
品質全体、アーキテクチャ、JSON、同時更新や不信な Git 管理領域への対処は未完成。
Revisor の呼出し元とデシリアライザ、成功・遮断・欠測の固定応答を同一版から
読み取れるようになったら、まず欠測時にレビューが通らないことを受信側で確認する。
