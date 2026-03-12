# Agent instructions (USD LSP Server)

Instructions for AI and automated agents contributing to this codebase.

## Project

- **What:** C++ Language Server Protocol (LSP) server for USDA editing, with VS Code and OpenUSD integration.
- **Stack:** C++, CMake, C++17, Google Test, clang-format, clang-tidy for naming and diagnostics.
- **Design:** See [README.md](README.md) for architecture, phases, and LSP feature mapping.

## Layout

- **Source:** Core library and server executable in `src/`. Headers next to implementation. The core library (`usd_lsp_core`) includes document, navigation, symbol, syntax (tree-sitter-usd), text_utils, and adapter (`usd_adapter`); linked by the server and tests. The server also uses [src/lsp.hpp](src/lsp.hpp) / [src/lsp.cpp](src/lsp.cpp) (JSON-RPC over stdio) and nlohmann/json (FetchContent, server only).
- **VS Code extension:** In `vscode-extension/` (TypeScript, vscode-languageclient); spawns the server and provides semantic highlighting for `.usda`.
- **Tests:** In `tests/`. Executables `test_document`, `test_navigation`, `test_symbol`, `test_syntax`, `test_text_utils`, and either `test_adapter` (stub) or `test_adapter_usd` (when USE_OPENUSD=ON) link to the core library and GTest.
- **Fixtures:** Multi-line USDA snippets in `tests/fixtures/` as `.usda` files (e.g. `simple.usda`, `with_relationship.usda`). Load from tests via paths relative to the test working directory (e.g. `fixtures/simple.usda`). Short one-line USDA can stay inline in test code.

## Code style and naming

Follow [.clang-tidy](.clang-tidy) and [.clang-format](.clang-format) at repo root:

- **Types (classes, structs, template parameters):** CamelCase (e.g. `Document`, `PrimSymbol`, `TextRange`).
- **Functions, variables, methods, members:** camelBack (e.g. `createFromPath`, `primPath()`).
- **Data members:** prefix `m_` (e.g. `m_text`, `m_primPath`).
- **Macros and global constants:** UPPER_CASE.

Run clang-format and clang-tidy where available so new code adheres to these rules.

**IDE / clangd:** [.clangd](.clangd) points the clangd extension at `build/` for the compilation database. For **pxr include resolution** in `adapter_usd.cpp` (and `test_adapter_usd.cpp`), configure with **`-DUSE_OPENUSD=ON`** and ensure pxr is found (e.g. vcpkg `usd` port or `PXR_DIR`). Then run CMake and build so `build/compile_commands.json` contains those files with the correct include paths. Without a build that includes the OpenUSD adapter, those files have no compile command and clangd/clang-tidy cannot find pxr headers.

## Build and test

- **Configure:** `cmake -B build` (optionally `-G Ninja` or on Windows `-G "Visual Studio 17 2022" -A x64`).
- **Build:** `cmake --build build`.
- **Test:** `ctest --test-dir build` or run test binaries from `build/tests/`.

## Current project state

- **Tree-sitter-usd:** Integrated via [cmake/TreeSitterUsd.cmake](cmake/TreeSitterUsd.cmake) (FetchContent). Pre-generated parser only; no Node.js at build time.
- **Syntax:** [src/syntax.hpp](src/syntax.hpp) / [src/syntax.cpp](src/syntax.cpp): `parseUsda(text)`, `UsdParseResult`, `createUsdaParser`/`deleteUsdaParser`, `incrementalParseUsda(...)`, `getTokens(result)`, `getDiagnostics(result, text)`, `extractSymbols(result, text, filePath)` → `DocumentSymbols`, `getNodeAtOffset(result, text, byteOffset)` → `NodeAtOffset`, `getAssetPathNodes(result, text)` → asset path ranges for find-references. Tree-sitter C API confined to syntax impl.
- **Symbol:** [src/symbol.hpp](src/symbol.hpp) / [src/symbol.cpp](src/symbol.cpp): `TextRange`, `PrimSymbol` (primPath, file, range, specifier, typeName), `PropertySymbol`, `RelationshipSymbol`, `DocumentSymbols` (prims, properties, relationships).
- **Text utils:** [src/text_utils.hpp](src/text_utils.hpp) / [src/text_utils.cpp](src/text_utils.cpp): `positionToOffset`, `offsetToPoint`, `applyEdits(oldText, edits)` → `(newText, vector<AppliedEdit>)`. `TextEdit`, `AppliedEdit` for LSP-style edits and tree-sitter edit descriptors.
- **Document:** [src/document.hpp](src/document.hpp) / [src/document.cpp](src/document.cpp): holds `m_text`, `m_path`, parser, and `UsdParseResult`. `setText`, `applyEdits(edits)`, `getParseResult()` (lazy/incremental parse), `getSymbols()` (recomputed from parse result). Move-only; destructor frees parser.
- **Adapter:** [src/adapter.hpp](src/adapter.hpp) (API only; no USD types). [src/adapter_stub.cpp](src/adapter_stub.cpp) (stub when `USE_OPENUSD=OFF`), [src/adapter_usd.cpp](src/adapter_usd.cpp) (real when `USE_OPENUSD=ON`; **only this file may include USD headers**). `resolveAssetPath(assetPath, anchorFilePath)` for resolving asset paths relative to a document, `getSchemaDocs`, `getAttributeDocs`, `listShaderNodeNames`. CMake option `USE_OPENUSD`; vcpkg toolchain + `usd` port for real adapter. See README “Building with OpenUSD (vcpkg)”.
- **Navigation:** [src/navigation.hpp](src/navigation.hpp) / [src/navigation.cpp](src/navigation.cpp): `resolveDefinition(doc, line, column)` → `optional<Location>` (prims, properties, relationships, asset paths), `resolveReferences(documents, currentDocPath, line, column)` → `vector<Location>` for find-references on asset paths, `getHover(doc, line, column)` → `optional<HoverInfo>`. Hover uses adapter `getSchemaDocs` / `getAttributeDocs` when available.
- **LSP:** [src/lsp.hpp](src/lsp.hpp) / [src/lsp.cpp](src/lsp.cpp): `runLspStdio()` — JSON-RPC over stdio, document store (URI → Document), `initialize`, `textDocument/didOpen`, `textDocument/didChange`, `textDocument/definition`, `textDocument/typeDefinition`, `textDocument/references`, `textDocument/hover`, `textDocument/semanticTokens` (full), `textDocument/semanticTokens/range`. Server executable links nlohmann/json (FetchContent). Placeholder for future `textDocument/completion` (adapter).
- **VS Code extension:** [vscode-extension/](vscode-extension/): TypeScript/Node extension that spawns the LSP server via stdio, registers language `usda` for `.usda` files, and uses server semantic tokens for highlighting. Config: `usd-lsp.server.path`, `usd-lsp.server.args`. See [vscode-extension/README.md](vscode-extension/README.md).
- **Tests:** `test_document`, `test_navigation`, `test_symbol`, `test_syntax`, `test_text_utils`, and `test_adapter` (stub) or `test_adapter_usd` (when USE_OPENUSD=ON). Fixtures in `tests/fixtures/`; test cwd is `build/tests/`. Syntax tests include `GetTokens_TypesInLegend` and `GetTokens_SingleLineRanges` for semantic-token legend consistency.
- **License:** GPL-3.0 ([LICENSE](LICENSE)); tree-sitter-usd attribution in README §9.
- **OpenUSD:** Integrated via **adapter only** (Phase 3). No file outside the adapter may include USD headers.
- **Next steps:** Phase 4 — rename, formatting (semantic tokens done). Phase 5 — cross-file resolution (reference graph, layer cache, `resolve_prim` across layers). Go-to-definition and find-references for asset paths (references, payloads, sublayers) are implemented; resolution uses adapter `resolveAssetPath(assetPath, anchorFilePath)`.
