# Method Hell

A statically typed, expression-oriented programming language built around method chains.

```javascript
Hell.stdin().ints().let(input =>
    input.at(0).add(input.at(1)).print()
)
```

## Goals

- Compile to native x86-64 executables for Windows and Linux.
- Enforce memory safety using scoped regions and static lifetime checking, without GC, reference counting or per-object heap allocation.
- Use a Rust compiler frontend and a C backend initially.
- Solve competitive programming problems with general-purpose language features.

## Specification

[Language specification v1.0](SPEC.md) defines syntax, type checking, region semantics, standard modules, native compilation and acceptance tests. It incorporates both specification reviews.

## Status

Bootstrap only. The compiler, runtime and standard library are not implemented yet.

```sh
cargo build
cargo test
cargo run -- --help
```

The first end-to-end targets are ABC478 C and E. Generated C must also be available for judges that accept C source.

See [AGENTS.md](AGENTS.md) for development and merge rules and [CHANGELOG.md](CHANGELOG.md) for changes.
