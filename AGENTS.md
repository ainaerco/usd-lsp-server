# Agent instructions (USD LSP Server)

Instructions for AI and automated agents contributing to this codebase.

## Project

- **What:** C++ LSP server for USDA editing; VS Code and OpenUSD integration.
- **Stack:** C++17, CMake, Google Test, clang-format, clang-tidy.
- **Design:** [README.md](README.md) — architecture, phases, LSP feature mapping.

## Layout

- **Source:** `src/` — core library `usd_lsp_core` (diagnostics, document, navigation, symbol, syntax/tree-sitter-usd, text_utils, adapter) and server executable. Headers next to impl. LSP: [lsp.hpp](src/lsp.hpp)/[lsp.cpp](src/lsp.cpp) (JSON-RPC stdio); nlohmann/json via FetchContent (server only).
- **VS Code:** `vscode-extension/` — TypeScript, spawns server, semantic highlighting for `.usda`.
- **Tests:** `tests/` — `test_document`, `test_diagnostics`, `test_navigation`, `test_symbol`, `test_syntax`, `test_text_utils`, `test_adapter` (stub) or `test_adapter_usd` (USE_OPENUSD=ON). Fixtures in `tests/fixtures/*.usda`; test cwd `build/tests/`, load as e.g. `fixtures/simple.usda`.

## Code style

[.clang-tidy](.clang-tidy) and [.clang-format](.clang-format): Types CamelCase; functions/variables/members camelBack; data members `m_`; macros/globals UPPER_CASE. Run clang-format and clang-tidy on new code.

**clangd:** [.clangd](.clangd) uses `build/` for compile_commands. For pxr in `adapter_usd.cpp` / `test_adapter_usd.cpp`: configure `-DUSE_OPENUSD=ON`, ensure pxr found (vcpkg `usd` or `PXR_DIR`), then build so those files get correct includes.

## Build and test

- Configure: `cmake -B build` (optional: `-G Ninja` or Windows `-G "Visual Studio 17 2022" -A x64`).
- Build: `cmake --build build`.
- Test: `ctest --test-dir build` or run binaries from `build/tests/`.

## Module summary

| Area | Key APIs / files |
|------|------------------|
| **Syntax** | [syntax.hpp/cpp](src/syntax.hpp): `parseUsda`, `UsdParseResult`, `getTokens`, `getDiagnostics`, `extractSymbols`, `getNodeAtOffset`, `getAssetPathNodes`. Tree-sitter C API in syntax only. |
| **Symbol** | [symbol.hpp/cpp](src/symbol.hpp): `TextRange`, `PrimSymbol`, `PropertySymbol`, `RelationshipSymbol`, `DocumentSymbols`. |
| **Text** | [text_utils.hpp/cpp](src/text_utils.hpp): `positionToOffset`, `offsetToPoint`, `applyEdits` (LSP-style + tree-sitter). |
| **Document** | [document.hpp/cpp](src/document.hpp): `m_text`, `m_path`, parser, `UsdParseResult`; `setText`, `applyEdits`, `getParseResult`, `getSymbols`. Move-only. |
| **Adapter** | [adapter.hpp](src/adapter.hpp) (API only). [adapter_stub.cpp](src/adapter_stub.cpp) (USE_OPENUSD=OFF), [adapter_usd.cpp](src/adapter_usd.cpp) (USE_OPENUSD=ON; **only file that may include USD headers**). `resolveAssetPath`, `getSchemaDocs`, `getAttributeDocs`, `getAttributeExpectedType`, `listShaderNodeNames`. |
| **Navigation** | [navigation.hpp/cpp](src/navigation.hpp): `resolveDefinition`, `resolveReferences`, `getHover` (adapter docs when available). |
| **Diagnostics** | [diagnostics.hpp/cpp](src/diagnostics.hpp): `getDocumentDiagnostics` — syntax + schema attribute type mismatch (adapter). |
| **LSP** | [lsp.hpp/cpp](src/lsp.hpp): `runLspStdio()`, document store; didOpen/didChange, publishDiagnostics, definition, typeDefinition, references, hover, semanticTokens (full + range). Future: completion. |

**Tree-sitter-usd:** [cmake/TreeSitterUsd.cmake](cmake/TreeSitterUsd.cmake) (FetchContent; pre-generated parser, no Node at build).

**License:** GPL-3.0 ([LICENSE](LICENSE)). Tree-sitter-usd attribution in README §9.

**Next:** Phase 4 — rename/formatting (semantic tokens done). Phase 5 — cross-file resolution (reference graph, layer cache). Go-to-definition and find-references for asset paths already use adapter `resolveAssetPath`.
