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

ブラウザ上で試せる [言語リファレンス・Playground](https://szkr01.github.io/MethodHell/) を公開しています。Playground はブラウザ専用のインタプリタで動作するため、ネイティブコンパイラにある静的な寿命検査や、実行されない分岐の型検査は省略しています。

サイトをローカルでプレビューする手順は次のとおりです（ビルドに Python 3、テストに Node.js が必要です）。

```sh
python3 scripts/build_site.py
node tests/test_site.mjs
python3 -m http.server 8000 --directory build/site
```

## ビルドと実行

対応環境は Linux x86-64 と Windows（MinGW-w64）です。ビルドには 128 ビット整数に対応した C++20 コンパイラ（GCC / Clang）と C11 コンパイラ、テストの実行には Python 3 が必要です。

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

- **Windows でのビルド**: MSYS2 UCRT64 の GCC を使用します（例：`g++ -std=c++20 -O2 src/main.cpp src/parser.cpp src/compiler.cpp -o hellc.exe`）。
- **出力先・コンパイラの指定**: `--target x86_64-windows` または `--target x86_64-linux` でターゲットを選び、`--cc` で使用する C コンパイラを指定できます（対応するツールチェーンが必要です）。
- **C コード出力（`--emit-c`）**: ランタイムを含んだ単一の C ファイルを出力します。GCC 拡張付きの C11 を受け付けるオンラインジャッジへそのまま提出できます。

## 設計の特徴

- C++20 で実装されたコンパイラが型検査・ジェネリクス特殊化を行い、VM やインタプリタを介さず C11 経由でネイティブバイナリを生成します。
- スコープ単位の領域（リージョン）でメモリを管理し、静的な寿命検査で安全性を保ちます。生成されるバイナリは GC・参照カウント・個別オブジェクトのヒープ割り当てを行いません。
- 静的関数、再帰、Record、ジェネリクス、モジュール分割、高階コールバックなどの汎用機能を備えています。

## ドキュメント・仕様・検証

- [docs/reference.md](docs/reference.md): ユーザー向けの言語リファレンス
- [examples/reference](examples/reference/README.md): 文法と標準 API の実行可能なコード集（`make test-examples` で一括検証）
- [SPEC.md](SPEC.md): 言語の規範仕様書
- [CHANGELOG.md](CHANGELOG.md) / [docs/verification.md](docs/verification.md): 変更履歴と検証・ベンチマーク結果
- [examples](examples): 競技プログラミング（ABC478 C / E）の解答例（E 問題は通常の言語機能のみで反復版 Kosaraju 法を実装）
