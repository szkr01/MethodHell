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

#### Added
- Implement the C++20 lexer/parser, static type checker, declaration and module resolution, generic specialization, region lifetime checking, and native C code generator.
- Implement numeric, string, tuple, record, option/result, Array/Cell, control-flow, static callback and recursive function facilities, plus math and collections modules.
- Provide a scoped OS-backed bump-allocation runtime, native compiler CLI, Make/CMake builds and Linux/Windows CI.
- Add a pure Method Hell iterative Kosaraju solution for ABC478 E, native conformance tests, C++ reference programs and reproducible benchmark/sanitizer scripts.

#### Changed
- Replace the Rust bootstrap with C++20 as requested; keep the existing language semantics and C backend.

#### Verification
- Linux x86-64: 46 positive, 19 static-error, 23 runtime-error language tests; module and standalone generated-C checks passed.
- ABC478 C/E: all six samples, 600 randomized oracle checks, and four N=200,000 cases passed; generated C passed ASan/UBSan on samples and a maximum-size E case (LeakSanitizer disabled).
- Record benchmark results and remaining validation limitations in docs/verification.md. Linux and Windows GitHub Actions passed (native ELF64 and PE32+ execution). Cross-compilation and actual judge submission are not yet verified.

#### Added
- Add `examples/reference/`: 24 independently executable examples covering language notation, all core and standard-module APIs, two import-only modules, and 17 intentional error examples, with a Japanese index.
- Add output/error checks for the reference collection to Make and Linux/Windows CI.

#### Fixed
- Parenthesize Float literals in generated C so negating a negative literal and subtracting a negative literal cannot form an unintended decrement token.

#### Verification
- All 24 reference programs, 12 intentional static errors and 5 intentional runtime errors passed locally on Linux x86-64, along with the existing 88 language cases and 610 ABC478 C/E integration cases.

#### Added
- Publish a Japanese GitHub Pages reference generated from SPEC.md, with full-text search, all 43 examples and the two reference modules.
- Add a responsive red-accented light/dark playground with syntax highlighting, editable stdin, output and errors, example loading, cancellation and source download.
- Implement an isolated browser AST interpreter and automatic Pages build, verification and deployment. The browser interpreter is not the native compiler and does not implement static region-lifetime or unexecuted-branch type checking.

#### Verification
- Browser interpreter: all 24 positive reference examples, five runtime-error examples, all six ABC478 C/E samples and two invalid programs passed under Node.js.

#### Changed
- Replace playground cards and centered content with a full-window, edge-to-edge split editor and I/O workspace, preserving the red theme and responsive stacked layout.

#### Fixed
- Remove the editor focus box, constrain workspace and pane heights to the available viewport, and keep code, line numbers, input and output scrolling inside their own panes.
- Synchronize syntax highlighting and line numbers directly with source scroll offsets, including long lines and long documents.

#### Verification
- Site build, JavaScript syntax check, all existing 24 reference programs, five runtime-error examples, six ABC478 samples and two invalid programs passed.

#### Added
- Add draggable, keyboard-adjustable splitters between the editor and console and between stdin and stdout, with responsive orientation on narrow screens.
- Add local inline ghost-text completion for Method Hell namespaces, built-in methods, common receiver/binding types, declared functions and Record members. Tab accepts, Escape dismisses, and Alt+Arrow cycles candidates.

#### Changed
- Remove the playground's explanatory footer; retain browser-runtime details in the repository README.

#### Verification
- Site build and JavaScript syntax checks passed; all previous browser interpreter checks and 20 completion checks passed. Completion uses tolerant syntax heuristics, not the native compiler's full type checker.

#### Fixed
- Version Pages entrypoints and their static dependencies with a content-derived cache key, so deployment updates cannot silently reuse the previous cached JavaScript or CSS.

#### Added
- Display a scrollable, cursor-anchored completion menu alongside inline ghost text, with method/symbol labels, Up/Down selection, Enter/Tab acceptance, mouse selection, and Escape dismissal. Keep the menu within the viewport and reposition it for editor scrolling and resizing.

#### Verification
- Site build, JavaScript syntax, all existing interpreter and completion tests, cache-key checks, and completion-menu metadata tests passed.

#### Added
- Adopt the supplied Method Hell SVG as the project icon in the README, reference site navigation and browser favicon; include the original asset in the versioned Pages build.

#### Verification
- Site build, unchanged SVG copy, versioned icon URLs and all interpreter/completion tests passed.

#### Changed
- Replace the project artwork with the supplied Method.Hell wordmark and matching symbol. Display the full wordmark in README and the symbol at navigation/favicon size. Use SVG viewports to trim surrounding whitespace while preserving the original PNG pixels.

#### Verification
- Site build, exact embedded PNG validation, both published assets, and all site tests passed.

#### Changed
- Separate the user-facing Japanese web reference into `docs/reference.md` instead of generating Pages directly from `SPEC.md`, and rewrite user-facing Japanese documentation (`docs/reference.md`, `examples/reference/README.md`, and site UI copy in `site/app.mjs` and `site/index.html`) for clarity while keeping `SPEC.md` untouched.
- Update `scripts/build_site.py`, `.github/workflows/pages.yml`, `README.md`, and `tests/test_site.mjs` to build, deploy, and verify the 15-chapter user reference.

#### Verification
- `python scripts/build_site.py`, `node --check site/app.mjs`, and `node tests/test_site.mjs` passed (15 reference chapters, 24 reference programs, 5 runtime errors, 6 contest samples, 2 invalid programs, 20 completion checks, cache-key and completion-menu checks).

#### Fixed
- Limit the supplied Method.Hell wordmark to README. Restore the previous reference-site navigation icon and favicon, and remove the README artwork from the Pages build.

#### Changed
- Center the README wordmark and expand the white margin on all four sides without altering its source image.

#### Changed
- Rewrite `README.md` in Japanese while preserving the centered `assets/logo.svg` wordmark, build instructions, architecture summary, and documentation links.

#### Verification
- Verified all relative links and commands in `README.md` against the repository layout.

#### Changed
- Clarify awkward phrasing in `README.md` (remove tautological reference description and simplify technical summary).

#### Verification
- Reviewed `README.md` phrasing, commands, and links against the repository layout.

#### Added
- Add a scrollable, closable program tab bar to Playground, with Ctrl+N / Ctrl+Alt+N and a + button for blank programs.
- Open samples and reference snippets next to the active program instead of replacing it. Reopen existing sample tabs without discarding edits, and retain each tab's code, input, output and editor selection/scroll position while switching.

#### Changed
- Scope reset, execution, and .hell downloads to the active program; stop an active execution when leaving its tab.

#### Verification
- Site build, JavaScript syntax checks, and site tests passed, including tab insertion, duplicate sample activation, independent drafts, reset and close.
