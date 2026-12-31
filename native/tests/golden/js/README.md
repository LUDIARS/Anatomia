# Node 22 による JS 互換性の期待値

[再生成手順](../context/README.md#再生成) と同じコマンドで作る。各ファイルは UTF-8 の JSON。文字列は UTF-16 コード単位で添字を数える。

## regex.json

`src/` の本体を TypeScript コンパイラで構文解析して正規表現リテラルを集める。`__tests__/`, `*.test.ts`, `public/` を除く。動的な `new RegExp(...)` はリテラルに含めない。

- `inputs` は共通の入力配列。空白の境界、結合文字、サロゲートペア、ソースのパスと識別子、構文の例を含む。
- `patterns` の各要素は `pattern`（区切りのスラッシュを除いた原文）、`flags`、`locations`、`matches` を持つ。同じリテラルはまとめて `locations` に `[ファイル,行,列]` を出現順で列挙する。行と列は1始まり。
- **全パターンを全入力に適用する**。`matches` は一致した入力だけを `[入力の添字,一致の配列]` で記録した疎な表。添字は0始まり。現れない入力は不一致として比較する。
- 一致1件は `[開始位置,一致した文字列,捕捉1,捕捉2,...]`。位置は0始まり。参加しなかったグループは `null`、空文字と区別する。各入力で `lastIndex` を0に戻し、`g` 付きは `matchAll` の全件、それ以外は `exec` の最初の1件を記録する。
- Unicode モードでない式は絵文字の片側だけに一致することがある。一致文字列や捕捉に単独のサロゲートが含まれた場合に限り、文字列全体を `{"utf16":[コード単位,...]}` で表す。各要素を16ビット整数としてその順に連結し、置換文字に変換せずに比較する。

## text.json

`strings[i]` が `input` と `length`、`lower`（toLowerCase）、NFC・NFD・NFKC・NFKD を持つ。`strings[i].compare[j]` は i と j の入力の `localeCompare` の結果で、言語は `locale` の en-US。`sortedUTF16` は同じ入力集合の引数なし `sort()` の結果。

## json.json

`JSON.parse` が受け付けない文章と、そのときの `message` の配列。

## path.json

`posix` と `win32` は同じ入力の配列。各要素の `normalize`, `isAbsolute`, `basename`, `dirname`, `extname`, `parse` は `input` 単独、`join`, `resolve` は `(base, input)`、`relative` は `(base, resolve の結果)` を各 API に渡した値。基準ディレクトリは固定する。
