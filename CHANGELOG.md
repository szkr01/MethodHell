# Changelog

## [Unreleased]

### 2026-12-15

#### Added
- Bootstrap repository and Rust CLI package.
- Define Method Hell v1.0 in SPEC.md, including region lifetimes, static typing, native compilation and competitive programming acceptance tests.
- Document squash-merge and changelog requirements in AGENTS.md.
- Add initial source examples and compiler CLI smoke tests.

#### Changed
- Resolve both design reviews: region polymorphism and conservative recursive lifetime rules, explicit result placement, Never, typed recursion, static declaration rules and precise runtime checks.

#### Verification
- cargo fmt --all -- --check and cargo test --offline passed (2 CLI tests). Language compilation remains unimplemented.
