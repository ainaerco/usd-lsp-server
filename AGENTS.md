# Agent instructions (USD LSP Server)

Instructions for AI and automated agents contributing to this codebase.

## Project

- **What:** C++ Language Server Protocol (LSP) server for USDA editing, with VS Code and OpenUSD integration.
- **Stack:** C++, CMake, C++17, Google Test, clang-format, clang-tidy for naming and diagnostics.
- **Design:** See [README.md](README.md) for architecture, phases, and LSP feature mapping.

## Layout

- **Source:** Core library and server executable in `src/`. Headers next to implementation (e.g. `document.hpp`, `document.cpp`, `syntax.hpp`, `syntax.cpp`). The core library (`usd_lsp_core`) includes document, symbol, and syntax (tree-sitter-usd) and is linked by the server and tests.
- **Tests:** In `tests/`. Executables `test_document`, `test_symbol`, `test_syntax` link to the core library and GTest.
- **Fixtures:** Multi-line USDA snippets in `tests/fixtures/` as `.usda` files. Load from tests via paths relative to the test working directory (e.g. `fixtures/simple.usda`). Short one-line USDA can stay inline in test code.

## Code style and naming

Follow [.clang-tidy](.clang-tidy) and [.clang-format](.clang-format) at repo root:

- **Types (classes, structs, template parameters):** CamelCase (e.g. `Document`, `PrimSymbol`, `TextRange`).
- **Functions, variables, methods, members:** camelBack (e.g. `createFromPath`, `primPath()`).
- **Data members:** prefix `m_` (e.g. `m_text`, `m_primPath`).
- **Macros and global constants:** UPPER_CASE.

Run clang-format and clang-tidy where available so new code adheres to these rules.

## Build and test

- **Configure:** `cmake -B build` (optionally `-G Ninja` or on Windows `-G "Visual Studio 17 2022" -A x64`).
- **Build:** `cmake --build build`.
- **Test:** `ctest --test-dir build` or run test binaries from `build/tests/`.

## Current project state

- **Tree-sitter-usd:** Integrated via [cmake/TreeSitterUsd.cmake](cmake/TreeSitterUsd.cmake) (FetchContent for tree-sitter core and [ColinKennedy/tree-sitter-usd](https://github.com/ColinKennedy/tree-sitter-usd)). Pre-generated parser only; no Node.js at build time.
- **Syntax layer:** [src/syntax.hpp](src/syntax.hpp) and [src/syntax.cpp](src/syntax.cpp) expose `parseUsda(text)` and `UsdParseResult` (root type, children, error nodes, descendant queries). Tree-sitter C API is confined to the syntax implementation.
- **Tests:** `test_document`, `test_symbol`, and `test_syntax` (valid fixture parse, prim_definition in tree, invalid input, empty input). Fixtures in `tests/fixtures/`; test working directory is `build/tests/`.
- **License:** GPL-3.0 ([LICENSE](LICENSE)), with attribution to tree-sitter-usd (Copyright (C) 2023 Colin Kennedy). See README §9.
- **OpenUSD:** Not yet integrated; no OpenUSD build or runtime dependency.
- **Next steps:** Phase 1 remainder (incremental parse, tokens, basic diagnostics if desired); Phase 2 (symbol index: prim/property/relationship extraction, single-file go-to-definition and hover) builds on the current layout.
