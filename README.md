# Method Hell

<p align="center">
  <img src="assets/logo.svg" alt="Method.Hell" width="560">
</p>

A statically typed, expression-oriented programming language built around method chains.

```javascript
Hell.stdin().ints().let(input =>
    input.at(0).add(input.at(1)).print()
)
```

## Reference and playground

[Language reference and interactive playground](https://szkr01.github.io/MethodHell/) (Japanese), generated from the user-facing reference ([docs/reference.md](docs/reference.md)) and examples. The browser uses a dedicated AST interpreter, not the native C++ compiler; it does not perform static region-lifetime or unexecuted-branch checks.

Preview locally (Python 3; Node.js for tests):

```sh
python3 scripts/build_site.py
node tests/test_site.mjs
python3 -m http.server 8000 --directory build/site
```

## Build and run

Requires a C++20 GCC or Clang toolchain with 128-bit integer support, and a C11 compiler for native output. Linux x86-64 and MinGW-w64 are the intended platforms. Tests require Python 3.

```sh
make
build/hellc check examples/sum.hell
build/hellc run examples/hello.hell
build/hellc build examples/abc478_c.hell -o build/abc478_c
build/hellc build examples/abc478_e.hell --emit-c -o build/abc478_e.c
make test
```

CMake builds the same compiler:

```sh
cmake -S . -B build/cmake
cmake --build build/cmake
```

On Windows use GCC from MSYS2 UCRT64, e.g. `g++ -std=c++20 -O2 src/main.cpp src/parser.cpp src/compiler.cpp -o hellc.exe`.
`--target x86_64-windows` / `--target x86_64-linux` select the native toolchain; `--cc` overrides the C compiler. The selected toolchain must support the requested target.
Generated C is self-contained and can be submitted to a judge that accepts C11 with GCC extensions.

## Design

- C++20 frontend, static typing and specialization; C11 code generation, no interpreter or VM.
- Scoped bump allocation, static lifetime checking, destination-passing ABI, stable Array/Cell headers.
- No GC, reference counting, or individual object heap allocations in generated programs.
- General-purpose built-ins, static functions, recursion, records, generics, modules, and higher-order callbacks.

## Specification and verification

[SPEC.md](SPEC.md) is the normative language specification. [CHANGELOG.md](CHANGELOG.md) records actual implementation and verification.
The two ABC478 solutions in [examples](examples) are written in Method Hell; the E solution implements iterative Kosaraju using only the ordinary language features.
Run `make test` for native execution, static and runtime negative tests, and randomized and full-size problem tests.
See [docs/verification.md](docs/verification.md) for measured results and outstanding verification work.
For executable examples of the complete language notation and standard APIs, see [examples/reference](examples/reference/README.md); run them with `make test-examples`.
