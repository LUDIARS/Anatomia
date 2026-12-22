# Anatomia — エージェント向けの入口

共通のルールの正本は [`CLAUDE.md`](./CLAUDE.md)。先に全部読む。ここにはルールを足さず、入口だけを置く。

## C++ 移行 (`native/`) の担当

- 司令塔: [`spec/tasks/cpp-migration/00-dots.md`](./spec/tasks/cpp-migration/00-dots.md)
- 担当: `spec/tasks/cpp-migration/<番号>-*.md` のうち、渡された 1 本。それと [`spec/plan/cpp-migration.md`](./spec/plan/cpp-migration.md)
- 移行の作業は CLAUDE.md の「例外: C++ 移行」に従い、`feat/cpp-native` へ GitHub の PR を出す。`main` へは出さない。
- 完了条件を自分で実行して確かめるまで終わらない。確かめていないことは「未確認」と書く。
