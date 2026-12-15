# Project instructions

- Treat SPEC.md as the normative language contract. Do not silently fill specification gaps or change semantics; document and resolve conflicting requirements before implementing them.
- Implement the compiler in C++20; generate safe C and compile it to x86-64 with GCC or Clang initially. No VM, GC, reference counting, per-object heap allocation or hidden problem-specific algorithms in generated programs.
- Use static types, static dispatch and region-polymorphic lifetime checking. Keep the runtime and built-ins minimal. Do not introduce dependencies, unnecessary abstractions, duplicated validation or speculative edge-case handling.
- Add focused positive/negative tests and lightweight smoke tests. Verify generated output, not merely compilation. Use ABC478 C/E and the acceptance criteria in SPEC.md for integration.
- Work on feature branches. Never commit or push directly to main except the initial empty repository seed. Open a pull request, validate the diff, squash merge, then sync local main. Never force-push main.
- Before every merge, update CHANGELOG.md under Unreleased with dated, concise entries describing actual changes and verification. Group by Added, Changed, Fixed, Removed as needed; do not invent results. Keep released entries unchanged and version only when a release is requested.
- Do not hardcode machine-specific paths. Keep commits focused and the working tree clean.
