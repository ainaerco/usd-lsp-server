# Agent instructions (USD LSP Server)

Instructions for AI and automated agents contributing to this codebase.

## Project

- **What:** C++ Language Server Protocol (LSP) server for USDA editing, with VS Code and OpenUSD integration.
- **Stack:** C++, CMake, C++17, Google Test, clang-format, clang-tidy for naming and diagnostics.
- **Design:** See [README.md](README.md) for architecture, phases, and LSP feature mapping.

## Layout

- **Source:** Core library and server executable live in `src/`. Headers are next to implementation (e.g. `document.hpp`, `document.cpp`).
- **Tests:** In `tests/`. Test executables link to the core library and GTest.
- **Fixtures:** Multi-line USDA snippets go in `tests/fixtures/` as `.usda` files. Load them from tests via paths relative to the test working directory (e.g. `fixtures/simple.usda`). Short one-line USDA can stay inline in test code.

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

## Current scaffold scope

- This scaffold has **no OpenUSD build** and **no tree-sitter** dependency. Core types (`Document`, `PrimSymbol`, etc.) are stubs for the architecture described in the README.
- Phase 1 (syntax/tree-sitter) and Phase 2 (symbol index) can be added on top of this layout without reshuffling.
