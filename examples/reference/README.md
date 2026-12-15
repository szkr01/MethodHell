# Method Hell リファレンス・サンプルコード集

[リファレンス](../../docs/reference.md) で解説している文法、型、組み込みメソッド、標準モジュール、宣言、メモリ管理（領域モデル）を、実際に動かして確認できるサンプル集です。

`01` から順番に読み進められる構成になっていますが、`lib/` を除くすべてのファイルは単体で実行できます（`lib/` 配下はインポート用のライブラリです）。各ファイルの先頭にある `// stdout:` には期待される標準出力、`// stdin:` にはサンプル入力が JSON 文字列で記録されています。

## 実行方法

リポジトリのルートディレクトリから次のように実行します。

```sh
make
build/hellc run examples/reference/01_literals.hell
build/hellc check examples/reference/07_generics.hell
make test-examples
```

- Windows 環境では `build/hellc` を `hellc.exe` に読み替えてください。
- 標準入力を使うサンプルは、たとえば `printf '10 20\n' | build/hellc run examples/reference/12_io.hell` のように実行できます。
- `make test-examples` を実行すると、正常系の出力、コンパイルエラー例、実行時エラー例をまとめて検証します。

## 正常系サンプル

| ファイル | 確認できる記法・機能 | リファレンス |
|---|---|---|
| [01_literals.hell](01_literals.hell) | 整数・浮動小数点・`Bool`・`String`、指数表記、Unicode・エスケープ、コメント、括弧、セミコロン、`Unit` | 第 2〜3 章 |
| [02_bindings.hell](02_bindings.hell) | `let`、`Hell.let`、シャドーイング、`Tuple` の自動展開、配列・`Tuple` のネスト分解、破棄記号 `_` | 第 4 章 |
| [03_static_functions.hell](03_static_functions.hell) | ラムダ式、`call`、複数型での特殊化、外側の変数の捕捉、高階関数 | 第 5 章 |
| [04_recursive_lambda.hell](04_recursive_lambda.hell) | `recursive`、`self` 参照、固定シグネチャの再帰ラムダ | 第 5 章 |
| [05_declarations.hell](05_declarations.hell) | `module`、`record`、`method`、`function`、`run`、`local`、`new`、`with`、文脈付きリテラル、`Never` | 第 3・11 章 |
| [06_named_recursion.hell](06_named_recursion.hell) | `recursiveFunction`、相互再帰、`recursiveMethod` | 第 5・11 章 |
| [07_generics.hell](07_generics.hell) | `$T`、ジェネリック Record・メソッド・関数、`Fn(T)->R`、型変数の置換 | 第 5・11 章 |
| [08_integer.hell](08_integer.hell) | `Int` / `UInt` / `Int128`、整数演算、比較、ビット演算、シフト、型変換、ラップアラウンド、`to` | 第 8〜9 章 |
| [09_float.hell](09_float.hell) | `Float` の演算、比較、絶対値、符号反転、`NaN`・`Infinity`・符号付きゼロ | 第 8〜9 章 |
| [10_bool.hell](10_bool.hell) | `Bool` の論理演算、短絡評価、`ifElse`・`then`・`select`、評価順序 | 第 4・6・9 章 |
| [11_string.hell](11_string.hell) | `String` の全メソッド、バイト列操作、数値パース、辞書順比較、連結、出力 | 第 9 章 |
| [12_io.hell](12_io.hell) | `stdin`、`ints`、`write`、`print`、`stdout`、EOF の扱い | 第 9・13 章 |
| [13_array_construction.hell](13_array_construction.hell) | 配列リテラル、`empty`、`array`、`generate`、`range`、多次元配列、別名参照 | 第 3・9 章 |
| [14_array_mutation.hell](14_array_mutation.hell) | `Array` の長さ・容量・取得・更新・追加・削除・スライス・同一性比較 | 第 7・9 章 |
| [15_array_iteration.hell](15_array_iteration.hell) | `forEach`、`map`、`filter`、`fold`、`any`、`all`、`find`、`join`、`equalsContent` | 第 6・9 章 |
| [16_tuple.hell](16_tuple.hell) | 異種型 `Tuple`、1 要素 `Tuple`、`at`、`len`、値による比較 | 第 3・9 章 |
| [17_cell_and_copy.hell](17_cell_and_copy.hell) | `Cell` の `get` / `set`、別名参照、`copy` による独立した複製 | 第 3・4・9 章 |
| [18_option_result.hell](18_option_result.hell) | `Some` / `None`、`Ok` / `Err` の生成、`Option` / `Result` の全メソッド、`Never` 分岐 | 第 3・9 章 |
| [19_control_flow.hell](19_control_flow.hell) | 状態付き `while`、`Hell.while`、`Tuple` による状態保持、条件付き処理 | 第 6 章 |
| [20_math.hell](20_math.hell) | `math` モジュールの全関数、同型数値の型推論 | 第 10 章 |
| [21_collections.hell](21_collections.hell) | `collections` モジュールの全関数、安定ソート、比較関数、二分探索 | 第 10 章 |
| [22_regions.hell](22_regions.hell) | 結果配置、領域間の深い複製、`Cell` への格納、再帰での動的結果の返却 | 第 7 章 |
| [23_modules.hell](23_modules.hell) | 修飾型名、`import`、`export`、公開・非公開宣言、型文字列のみの依存 | 第 12 章 |
| [24_type_signatures.hell](24_type_signatures.hell) | `Array<T>`、`Cell<T>`、`Tuple<T,U>`、`Option<T>`、`Result<T,E>`、`Fn()->R`、`Tuple<>` | 第 3 章 |

`23_modules.hell` は [lib/geometry.hell](lib/geometry.hell) と [lib/measure.hell](lib/measure.hell) をインポートして動作します（`measure.hell` は型文字列からのみ参照されるライブラリです）。

なお、`22_regions.hell` の再帰関数で配列を返す例では、保守的な再帰寿命検査に合わせて明示的に `.copy()` を使っています。効率よく配列を構築したい実コードでは、`generate` や長寿命の可変配列の更新を利用してください。

## エラー例（禁止される記法・実行時チェック）

[negative/](negative/) ディレクトリには、意図的にエラーとなるサンプルをまとめています。先頭の `// error: compile` はコンパイルエラー、`// error: runtime` は実行時エラーになることを示します。

- **コンパイルエラー（12 件）**: 型の不一致、代入、直接関数呼び出し、異種要素の配列、型文脈のない空配列、短寿命な値の返却・格納、静的関数の脱出、静的名前空間の束縛、自己参照型、動的な `Tuple` 添字、`Never` に対するメソッドチェーン。
- **実行時エラー（5 件）**: 配列の添字範囲外、`None` の `unwrap`、整数のゼロ除算、列挙中の配列長変更、`Hell.panic`。

競技プログラミングのまとまった実装例は、[ABC478 C](../abc478_c.hell) と [ABC478 E](../abc478_e.hell) もあわせて参照してください。
