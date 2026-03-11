# Agent instructions (USD LSP Server)

Instructions for AI and automated agents contributing to this codebase.

## Project

- **What:** C++ Language Server Protocol (LSP) server for USDA editing, with VS Code and OpenUSD integration.
- **Stack:** C++, CMake, C++17, Google Test, clang-format, clang-tidy for naming and diagnostics.
- **Design:** See [README.md](README.md) for architecture, phases, and LSP feature mapping.

## Layout

- **Source:** Core library and server executable in `src/`. Headers next to implementation. The core library (`usd_lsp_core`) includes document, navigation, symbol, syntax (tree-sitter-usd), and text_utils; linked by the server and tests. The server also uses [src/lsp.hpp](src/lsp.hpp) / [src/lsp.cpp](src/lsp.cpp) (JSON-RPC over stdio) and nlohmann/json (FetchContent, server only).
- **Tests:** In `tests/`. Executables `test_document`, `test_navigation`, `test_symbol`, `test_syntax` link to the core library and GTest.
- **Fixtures:** Multi-line USDA snippets in `tests/fixtures/` as `.usda` files (e.g. `simple.usda`, `with_relationship.usda`). Load from tests via paths relative to the test working directory (e.g. `fixtures/simple.usda`). Short one-line USDA can stay inline in test code.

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

- **Tree-sitter-usd:** Integrated via [cmake/TreeSitterUsd.cmake](cmake/TreeSitterUsd.cmake) (FetchContent). Pre-generated parser only; no Node.js at build time.
- **Syntax:** [src/syntax.hpp](src/syntax.hpp) / [src/syntax.cpp](src/syntax.cpp): `parseUsda(text)`, `UsdParseResult`, `createUsdaParser`/`deleteUsdaParser`, `incrementalParseUsda(...)`, `getTokens(result)`, `getDiagnostics(result, text)`, `extractSymbols(result, text, filePath)` → `DocumentSymbols`, `getNodeAtOffset(result, text, byteOffset)` → `NodeAtOffset`. Tree-sitter C API confined to syntax impl.
- **Symbol:** [src/symbol.hpp](src/symbol.hpp) / [src/symbol.cpp](src/symbol.cpp): `TextRange`, `PrimSymbol` (primPath, file, range, specifier, typeName), `PropertySymbol`, `RelationshipSymbol`, `DocumentSymbols` (prims, properties, relationships).
- **Text utils:** [src/text_utils.hpp](src/text_utils.hpp) / [src/text_utils.cpp](src/text_utils.cpp): `positionToOffset`, `offsetToPoint`, `applyEdits(oldText, edits)` → `(newText, vector<AppliedEdit>)`. `TextEdit`, `AppliedEdit` for LSP-style edits and tree-sitter edit descriptors.
- **Document:** [src/document.hpp](src/document.hpp) / [src/document.cpp](src/document.cpp): holds `m_text`, `m_path`, parser, and `UsdParseResult`. `setText`, `applyEdits(edits)`, `getParseResult()` (lazy/incremental parse), `getSymbols()` (recomputed from parse result). Move-only; destructor frees parser.
- **Navigation:** [src/navigation.hpp](src/navigation.hpp) / [src/navigation.cpp](src/navigation.cpp): `resolveDefinition(doc, line, column)` → `optional<Location>`, `getHover(doc, line, column)` → `optional<HoverInfo>`. Single-file only.
- **LSP:** [src/lsp.hpp](src/lsp.hpp) / [src/lsp.cpp](src/lsp.cpp): `runLspStdio()` — JSON-RPC over stdio, document store (URI → Document), `initialize`, `textDocument/didOpen`, `textDocument/didChange`, `textDocument/definition`, `textDocument/hover`. Server executable links nlohmann/json (FetchContent).
- **Tests:** `test_document`, `test_navigation`, `test_symbol`, `test_syntax` (parse, incremental parse, tokens, diagnostics, symbol extraction, node-at-offset, definition, hover). Fixtures in `tests/fixtures/`; test cwd is `build/tests/`.
- **License:** GPL-3.0 ([LICENSE](LICENSE)); tree-sitter-usd attribution in README §9.
- **OpenUSD:** Not integrated.
- **Next steps:** Phase 3 — OpenUSD integration via **adapter API** only (no other files may include USD headers). Phase 4 — rename, formatting, semantic tokens. Phase 5 — cross-file resolution (reference graph, layer cache, `resolve_prim` across layers, using the adapter). Preparation for Phase 3: see README §6.3 (adapter API design, stub adapter, CMake option, call-site notes).
