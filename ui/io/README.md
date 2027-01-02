# シーンごとの IN/OUT

<!-- node ui/tools/build.mjs が作る。手で直さない -->

シーンが、どの操作に何を渡し、答えのどの欄を使うか。宣言と操作の形から作る。同じ名前の `.json` は機械が読む物、`.md` は人が読む物で、中身は同じ。

| シーン | 題 | 読む | 行う | まだ口が無い物 |
|---|---|---|---|---|
| [`branch-diff`](branch-diff.md) | ブランチの変更 | 3 | 0 |  |
| [`business-domain`](business-domain.md) | ビジネスのドメインの中身 | 2 | 1 |  |
| [`business-domains`](business-domains.md) | ビジネスのドメイン | 3 | 1 |  |
| [`classes`](classes.md) | クラスのつながり | 3 | 1 |  |
| [`code-domain`](code-domain.md) | コードのドメインの中身 | 4 | 1 | 1 |
| [`code-domains`](code-domains.md) | コードのドメイン | 6 | 1 |  |
| [`domain-drafts`](domain-drafts.md) | 仕様からドメインを作る | 1 | 3 | 1 |
| [`domain-proposals`](domain-proposals.md) | 仕様からドメインの案を作る (規則で) | 1 | 3 | 1 |
| [`entrypoint`](entrypoint.md) | 入口から届く所 | 2 | 1 |  |
| [`entrypoints`](entrypoints.md) | 入口 | 3 | 1 |  |
| [`graph`](graph.md) | つながりの図 | 3 | 1 |  |
| [`graph-group`](graph-group.md) | まとまりの中 | 5 | 1 |  |
| [`hotspots`](hotspots.md) | 目立つ関数 | 3 | 1 |  |
| [`jobs`](jobs.md) | 仕事 | 2 | 0 |  |
| [`organization`](organization.md) | ドメインの整理 | 2 | 0 |  |
| [`orphans`](orphans.md) | どこにも入らない関数 | 2 | 2 | 1 |
| [`program-domain`](program-domain.md) | プログラムのドメインの中身 | 2 | 1 |  |
| [`program-domains`](program-domains.md) | プログラムのドメイン | 3 | 1 |  |
| [`project`](project.md) | プロジェクトの入口 | 3 | 2 |  |
| [`project-settings`](project-settings.md) | プロジェクトの設定 | 2 | 3 | 1 |
| [`projects`](projects.md) | プロジェクト | 2 | 1 | 1 |
| [`refactoring`](refactoring.md) | 直した方がよい所 | 3 | 2 |  |
| [`scene`](scene.md) | シーンの中身 | 2 | 1 |  |
| [`scene-knowledge`](scene-knowledge.md) | シーンの記録 | 2 | 1 |  |
| [`scene-list`](scene-list.md) | シーン | 3 | 1 |  |
| [`scene-record`](scene-record.md) | シーンの記録の中身 | 1 | 0 |  |
| [`search`](search.md) | 言葉で探す | 2 | 2 |  |
| [`source`](source.md) | コード | 2 | 1 |  |
| [`spec-links`](spec-links.md) | 仕様とのつながり | 3 | 1 |  |
| [`taxonomy`](taxonomy.md) | 前の形の分け方 | 2 | 0 |  |
| [`test-suggestions`](test-suggestions.md) | テストの案 | 1 | 1 | 1 |
| [`unassigned`](unassigned.md) | 関数をドメインに入れる | 2 | 2 |  |
| [`usage`](usage.md) | 使用量 | 3 | 0 | 1 |
