# Method Hell

<p align="center">
  <img src="assets/logo.svg" alt="Method.Hell" width="560">
</p>

メソッドチェーンとラムダ式だけで処理を記述する、静的型付け・式指向のジョークプログラミング言語です。

```javascript
Hell.stdin().ints().let(input =>
    input.at(0).add(input.at(1)).print()
)
```

## リファレンスと Playground

[言語リファレンス・ブラウザ Playground](https://szkr01.github.io/MethodHell/) は、ユーザー向けリファレンス（[docs/reference.md](docs/reference.md)）とサンプルコード集から生成されています。ブラウザ上では専用の AST インタプリタで動作するため、ネイティブ C++ コンパイラが行う静的な領域寿命検査や未実行分岐の型検査は行いません。

ローカルでプレビューする場合（Python 3、テストには Node.js が必要です）：

```sh
python3 scripts/build_site.py
node tests/test_site.mjs
python3 -m http.server 8000 --directory build/site
```

## ビルドと実行

コンパイラのビルドには 128 ビット整数に対応した C++20 コンパイラ（GCC または Clang）、ネイティブ実行ファイルの生成には C11 コンパイラが必要です。Linux x86-64 と MinGW-w64 を対象としています。テストの実行には Python 3 が必要です。

```sh
make
build/hellc check examples/sum.hell
build/hellc run examples/hello.hell
build/hellc build examples/abc478_c.hell -o build/abc478_c
build/hellc build examples/abc478_e.hell --emit-c -o build/abc478_e.c
make test
```

CMake でも同じコンパイラをビルドできます。

```sh
cmake -S . -B build/cmake
cmake --build build/cmake
```

Windows 環境では MSYS2 UCRT64 の GCC を使用します（例：`g++ -std=c++20 -O2 src/main.cpp src/parser.cpp src/compiler.cpp -o hellc.exe`）。
`--target x86_64-windows` / `--target x86_64-linux` でネイティブ出力のターゲットを選択でき、`--cc` で使用する C コンパイラを上書きできます（指定したターゲットに対応するツールチェーンが必要です）。
`--emit-c` で生成される C コードは単体で完結しており、GCC 拡張付きの C11 を受け付けるオンラインジャッジへそのまま提出できます。

## 設計の特徴

- C++20 フロントエンドによる静的型付け・ジェネリクス特殊化と、インタプリタや VM を介さない C11 コード生成。
- スコープ単位のバンプアロケーション、静的な領域寿命検査、結果配置（destination-passing）ABI、アドレスが移動しない `Array` / `Cell` ヘッダ。
- 生成されるプログラムは GC・参照カウント・個別オブジェクトのヒープ割り当てを行いません。
- 汎用的な組み込み機能、静的関数、再帰、Record、ジェネリクス、モジュール、高階コールバックを備えています。

## ドキュメント・仕様・検証

- ユーザー向けの言語解説は [docs/reference.md](docs/reference.md)、実行可能なコード集は [examples/reference](examples/reference/README.md) を参照してください（`make test-examples` で一括検証できます）。
- 言語の規範仕様は [SPEC.md](SPEC.md)、実装と検証の履歴は [CHANGELOG.md](CHANGELOG.md) に記録しています。
- [examples](examples) には競技プログラミング（ABC478 C / E）の解答例を収録しています。E 問題の解答は、特別な組み込み機能を使わず通常の言語機能だけで反復版 Kosaraju 法を実装しています。
- `make test` を実行すると、ネイティブ実行、静的・実行時エラーテスト、ランダムテストおよび最大サイズ入力のテストが走ります。測定結果と残っている検証項目は [docs/verification.md](docs/verification.md) を参照してください。
