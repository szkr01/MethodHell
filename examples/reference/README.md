# Method Hell 言語リファレンス・実行例

仕様書 [SPEC.md](../../SPEC.md) の文法、型、組み込みメソッド、標準モジュール、宣言、領域管理を実際のソースで確認するためのコード集。
`01` から順に読めるが、各ファイルは独立した実行プログラムである（`lib/` はインポート専用）。
各ソース先頭の `// stdout:` は期待出力をJSON文字列で記録している。入力を使うファイルには `// stdin:` もある。

## 実行方法

リポジトリのルートから：

```sh
make
build/hellc run examples/reference/01_literals.hell
build/hellc check examples/reference/07_generics.hell
make test-examples
```

Windowsではコンパイラ実行ファイルを `hellc.exe` に読み替える。
標準入力の例は、例えば `printf '10 20\n' | build/hellc run examples/reference/12_io.hell` で実行できる。
`make test-examples` は正常系の出力、静的エラー、実行時エラーをすべて検証する。

## 正常系

| ファイル | 確認できる記法・機能 | 仕様 |
|---|---|---|
| [01_literals.hell](01_literals.hell) | 整数・浮動小数点・Bool・String、指数、Unicode・エスケープ、コメント、括弧、セミコロン、Unit | §2–3 |
| [02_bindings.hell](02_bindings.hell) | `let`、`Hell.let`、シャドーイング、Tupleの自動展開、配列・Tupleのネスト分解、`_` | §4.3 |
| [03_static_functions.hell](03_static_functions.hell) | ラムダ、`call`、複数具体化、捕捉、高階関数 | §5.1 |
| [04_recursive_lambda.hell](04_recursive_lambda.hell) | `recursive`、self参照、固定シグネチャ | §5.2 |
| [05_declarations.hell](05_declarations.hell) | `module`、`record`、`method`、`function`、`run`、`local`、`new`、`with`、文脈付きリテラル、Never | §3・11 |
| [06_named_recursion.hell](06_named_recursion.hell) | `recursiveFunction`、相互再帰、`recursiveMethod` | §5.2・11 |
| [07_generics.hell](07_generics.hell) | `$T`、ジェネリックRecord・メソッド・関数、`Fn(T)->R`、型変数の置換 | §5.3・11.3 |
| [08_integer.hell](08_integer.hell) | Int/UInt/Int128、全整数演算、比較、ビット演算、シフト、型変換、ラップアラウンド、`to` | §8・9.3 |
| [09_float.hell](09_float.hell) | Float演算、比較、絶対値、符号反転、NaN・Infinity・符号付きゼロ | §8・9.3 |
| [10_bool.hell](10_bool.hell) | Bool演算、短絡評価、`ifElse`・`then`・`select`、評価順 | §4.1・6・9.4 |
| [11_string.hell](11_string.hell) | 全Stringメソッド、バイト列、パース、辞書順、連結、出力 | §9.5 |
| [12_io.hell](12_io.hell) | `stdin`、`ints`、`write`、`print`、`stdout`、EOF | §9.1・13 |
| [13_array_construction.hell](13_array_construction.hell) | 配列リテラル、`empty`、`array`、`generate`、`range`、多次元配列、別名 | §3・9.1 |
| [14_array_mutation.hell](14_array_mutation.hell) | Arrayの長さ・容量・取得・更新・追加・削除・スライス・同一性 | §7.4・9.6 |
| [15_array_iteration.hell](15_array_iteration.hell) | `forEach`、`map`、`filter`、`fold`、`any`、`all`、`find`、`join`、`equalsContent` | §6・9.6 |
| [16_tuple.hell](16_tuple.hell) | 異種型Tuple、一要素Tuple、`at`、`len`、値比較 | §3・9.7 |
| [17_cell_and_copy.hell](17_cell_and_copy.hell) | Cellのget/set、別名、`copy`、共有した値の独立複製 | §3.4・4.4・9.7 |
| [18_option_result.hell](18_option_result.hell) | Some/None、Ok/Errの生成、全Option/Resultメソッド、Never分岐 | §3.1・9.8 |
| [19_control_flow.hell](19_control_flow.hell) | 状態付き`while`、`Hell.while`、Tuple状態、条件付き処理 | §6 |
| [20_math.hell](20_math.hell) | mathの全関数、同型数値の型解決 | §10.1 |
| [21_collections.hell](21_collections.hell) | collectionsの全関数、安定ソート、比較関数、二分探索 | §10.2 |
| [22_regions.hell](22_regions.hell) | 結果配置、領域間の深い複製、Cellへの格納、再帰での動的結果 | §7 |
| [23_modules.hell](23_modules.hell) | 修飾型名、`import`、`export`、公開・非公開宣言、型のみの依存 | §12 |
| [24_type_signatures.hell](24_type_signatures.hell) | `Array<T>`、`Cell<T>`、`Tuple<T,U>`、`Option<T>`、`Result<T,E>`、`Fn()->R`、`Tuple<>` | §3.2 |

23番は [lib/geometry.hell](lib/geometry.hell) と [lib/measure.hell](lib/measure.hell) を実際に読み込む。後者は型文字列からのみ参照するライブラリである。

## 禁止される記法・安全性

[negative/](negative/) は意図的に失敗するサンプル。先頭コメントの `// error: compile` または `// error: runtime` が期待する失敗段階を示す。

- 静的エラー（12件）：型の不一致、代入、直接関数呼び出し、異種配列、型のない空配列、短寿命値の返却・格納、関数の脱出、名前空間の束縛、循環型、動的Tuple添字、Neverのチェーン。
- 実行時エラー（5件）：添字範囲外、Noneのunwrap、整数ゼロ除算、列挙中の長さ変更、panic。

現行の保守的な再帰領域検査に合わせ、22番の再帰による配列の返却は明示的な copy を使用する（小規模な記法の実演であり、効率のよい配列構築には generate や長寿命の可変配列を用いる）。

競技プログラミングのまとまった実例は既存の [ABC478 C](../abc478_c.hell) と [ABC478 E](../abc478_e.hell) を参照。
