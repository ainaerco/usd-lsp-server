# OpenUSD LSP — Design & Implementation Plan

A Language Server Protocol (LSP) server for **USDA editing** with **VS Code** and **OpenUSD** integration.

---

## Table of Contents

1. [Overview & Goals](#1-overview--goals)
2. [Technical Decisions](#2-technical-decisions)
3. [Architecture](#3-architecture)
4. [LSP Feature Mapping](#4-lsp-feature-mapping)
5. [Hard Problems & Strategies](#5-hard-problems--strategies)
6. [Implementation Plan](#6-implementation-plan)
7. [Tree-Sitter Grammar](#7-tree-sitter-grammar)
8. [Future Features](#8-future-features)
9. [License](#9-license)

---

## Building and testing

Use **CMake Presets** (no hard-coded paths): `cmake --preset <name>` then `cmake --build --preset <name>`. See `CMakePresets.json` for preset names (e.g. **default**, **windows-default**, **vcpkg-openusd**, **windows-vcpkg-openusd**).

Or configure manually: `cmake -B build` (on Windows: `-G "Visual Studio 17 2022" -A x64`; or `-G Ninja` elsewhere). Build: `cmake --build build` (add `--config Release` for multi-config). Test: `ctest --test-dir build --output-on-failure` (with `-C Release` for Visual Studio).

### Building with OpenUSD (vcpkg)

To enable the OpenUSD adapter (schema docs, attribute docs, asset resolution for Phase 5), install the `usd` port in vcpkg, then configure using **CMake Presets** (no hard-coded paths):

```bash
# In your vcpkg install (set VCPKG_ROOT to that path, or export it)
vcpkg install usd:x64-windows

# Use a preset (VCPKG_ROOT must be set in your environment)
export VCPKG_ROOT=/path/to/your/vcpkg   # or set VCPKG_ROOT on Windows
cmake --preset vcpkg-openusd             # or windows-vcpkg-openusd on Windows
cmake --build --preset vcpkg-openusd
```

Available presets (see `CMakePresets.json`):

- **default** / **windows-default** — build without OpenUSD (stub adapter)
- **vcpkg-openusd** / **windows-vcpkg-openusd** — build with OpenUSD; requires `VCPKG_ROOT` in the environment pointing at your vcpkg installation
- **windows-vcpkg-openusd-clang** — Windows + OpenUSD using **clang-cl** (MSVC ABI) with Ninja. For full adapter support (including SdrRegistry) when building with Clang. Requires **LLVM** (e.g. from llvm.org) with `clang-cl.exe` in PATH. Run CMake from **“x64 Native Tools Command Prompt for VS”** (or after `vcvarsall.bat`) so clang-cl finds the MSVC runtime and vcpkg libraries.

**Building with Clang on Windows:** vcpkg builds USD with MSVC. If you build with `clang++.exe` (GNU-style Clang), the SdrRegistry test can crash (ABI mismatch). Use **clang-cl** instead: preset **windows-vcpkg-openusd-clang** (Ninja + clang-cl; run from a VS Developer Command Prompt with LLVM in PATH), or manually: `-G "Visual Studio 17 2022" -A x64 -T ClangCL` (requires the “C++ Clang tools for Windows” component in the Visual Studio Installer).

Without a preset, you can still pass the vcpkg toolchain and options manually; `VCPKG_ROOT` must be set (environment or `-DVCPKG_ROOT=...`) when using `cmake/toolchain-vcpkg.cmake`. Without `USE_OPENUSD` (default), the server uses a stub adapter; hover and navigation work, but schema/attribute documentation from OpenUSD is not available.

### Editor integration (VS Code)

A **VS Code extension** in [vscode-extension/](vscode-extension/) starts the LSP server and provides semantic code highlighting, go-to-definition (prims, properties, and asset paths: references, payloads, sublayers), go-to-type-definition and find-references for asset paths, hover for `.usda` files, and **diagnostics** (squiggly lines). The server sends `textDocument/publishDiagnostics` on open and change: parse errors from the tree-sitter grammar and, when built with OpenUSD, **schema attribute type mismatches** (e.g. declaring `int radius` on a `Sphere` prim when the schema expects `float` or `double`). Build the C++ server first (see above), then from the repo root press **F5** (Run Extension) to launch a Development Host with the extension, or see [vscode-extension/README.md](vscode-extension/README.md) for packaging and settings. Semantic highlighting is driven by the server’s `textDocument/semanticTokens`; enable **Editor: Semantic Highlighting** in VS Code to see it.

---

## 1. Overview & Goals

### Goal

Design an LSP server focused on **USDA editing** with integration into **VS Code** and the **OpenUSD ecosystem**.

### Target Features

- Autocomplete
- Go-to definition (sublayers, references, payloads, prim targets)
- Hover documentation
- Rename symbol
- Code formatting
- Semantic tokens
- Shader discovery
- Plugin-based schema loading
- Code highlight

### Key Architectural Decisions

| Decision     | Choice                                      |
|-------------|---------------------------------------------|
| **File focus** | Primarily `.usda` files. Binary formats (`.usdc`, `.usdz`) may be supported later but are not primary editing targets. |

---

## 2. Technical Decisions

### 2.1 Parsing Options

#### Option A: OpenUSD Sdf Parser

From OpenUSD runtime. Example API: `SdfLayer::Open()`.

| Pros | Cons |
|------|------|
| Accurate USDA parsing | Requires complete files |
| Produces real USD structures | No incremental parsing |
| Supports metadata, prim hierarchy, references | No token stream / keyword positions |
| Fully compatible with USD runtime | Poor for syntax highlighting |

**Conclusion:** Good for **semantic validation**, not for **editor tooling**.

---

#### Option B: tinyusdz

GitHub project: [tinyusdz](https://github.com/tinyusdz/tinyusdz).

| Pros | Cons |
|------|------|
| Lightweight | No schema system |
| Parses USDA/USDZ/USDC | No plugin system |
| AST-like structure | No shader discovery / asset resolver |
| Easier integration than full USD | Not fully aligned with OpenUSD behavior |

**Conclusion:** Good semantic parser but **not designed for LSP editing workflows**.

---

#### Option C: tree-sitter (Custom USDA Grammar)

Widely used in modern language servers.

| Pros | Cons |
|------|------|
| Incremental parsing | Must implement grammar |
| Handles incomplete code | No semantic understanding |
| Token positions, syntax tree on edits | Requires additional semantic analysis layer |
| Excellent for highlighting, semantic tokens, formatting | |

**Conclusion:** Best solution for **editor-side parsing**.

**Existing implementation:** https://github.com/ColinKennedy/tree-sitter-usd

---

### 2.2 Implementation Language

| Language | Pros | Cons |
|----------|------|------|
| **C++** | Direct OpenUSD integration, high performance | LSP libraries less mature |
| **Rust** | Excellent LSP ecosystem, tree-sitter integration, memory safety | Learning curve, OpenUSD bindings less common |

> Note: Rust bindings exist but looks incomplete: https://github.com/vfx-rs/usd-bind

---

### 2.3 Recommended Stack

```
C++ or Rust LSP server
        +
tree-sitter-usd parser
        +
    OpenUSD runtime
```

Optional enhancement:

```
tree-sitter (syntax)
        ↓
tinyusdz (semantic parsing)
        ↓
OpenUSD runtime (schemas/plugins)
```

---

### 2.4 Final Recommendation

Best long-term architecture:

```
   tree-sitter-usd
          │
          ▼
    syntax tree
          │
          ▼
  semantic analyzer
          │
          ▼
  OpenUSD runtime
```

This provides:

- Fast incremental editing
- Accurate USD semantics
- Extensibility for large film assets

---

## 3. Architecture

### 3.1 High-Level Hybrid Architecture

```
    VS Code
        │
        ▼
USD LSP Server
        │
        ├── Syntax Parser (tree-sitter)
        │   • tokens
        │   • incremental parsing
        │   • syntax tree
        │
        ├── Semantic Analyzer
        │   • prim symbol table
        │   • relationship targets
        │   • attribute index
        │
        └── OpenUSD Runtime
            • UsdSchemaRegistry
            • SdrRegistry (shader discovery)
            • PlugRegistry (plugins)
            • ArResolver (asset paths)
```

**Core principle:** Separate three concerns — **syntax parsing**, **semantic understanding**, **navigation index**.

---

### 3.2 Three Engines (Minimal Architecture View)

```
                VSCode
                  │
                  │ LSP
                  ▼
            USD LSP Server
                  │
 ┌────────────────┼─────────────────┐
 │                │                 │
Syntax Engine  Semantic Engine   Symbol Index
(tree-sitter)  (USD runtime)     (cross-file DB)
 │                │                 │
CST + tokens   Schema metadata   Prim locations
incremental    shader registry   reference graph
updates        asset resolver    property targets
```

---

### 3.3 Syntax Engine

- **Input:** tree-sitter USDA grammar.
- **Responsibilities:**
  - Incremental parsing
  - Syntax tree (CST) + token ranges
  - Comments and whitespace
- **Provides:** hover ranges, semantic tokens, formatting, symbol extraction.

---

### 3.4 Semantic Engine

Uses OpenUSD runtime components.

**Key APIs:**

- `UsdSchemaRegistry`
- `SdrRegistry`
- `PlugRegistry`
- `ArResolver`

**Responsibilities:**

- Schema metadata, attribute definitions
- Shader nodes, plugin discovery
- Asset resolution

**Example (autocomplete):**

For `def Sphere "Ball" { float radius }`, `radius` comes from `UsdGeomSphere`.

---

### 3.5 Symbol Index (Core LSP Structure)

The symbol index is the backbone of navigation. It stores scene-graph symbols from all open files.

**Symbol model:**

```
Symbol
 ├ name
 ├ type
 ├ path
 ├ file
 ├ range
 └ schema
```

**Example scene:**

```
/World
/World/Char
/World/Char/Body
/World/Char/Material
```

Symbol table enables: go-to-definition, rename, relationship resolution, reference navigation.

---

### 3.6 Symbol Index Data Structures

**Prim table — `PrimSymbol`:**

| Field       | Description   |
|------------|---------------|
| `prim_path` | e.g. `/World`, `/World/Char` |
| `file`      | Source file   |
| `text_range`| Location      |
| `specifier` | def / over / class |
| `type_name` | Schema type   |

**Property table — `PropertySymbol`:**

| Field           | Example                |
|-----------------|------------------------|
| `prim_path`     | `/World`               |
| `property_name` | `intensity`            |
| `property_type` | `float`                |
| `file`, `text_range` | Location        |

Example: `/World/Light.intensity`

**Relationship table — `RelationshipSymbol`:**

| Field        | Description      |
|-------------|------------------|
| `prim_path` | Owning prim      |
| `name`      | e.g. `material:binding` |
| `targets`   | Target paths     |
| `range`     | Text range       |

Example: `/World/Table.material:binding`

---

### 3.7 Cross-File Navigation (The Hard Problem)

**Example:**

```usda
def "Table"
{
    rel material:binding = </Looks/Wood>
}
```

The LSP must resolve `/Looks/Wood`, which may be defined in `looks.usda`, `materials.usda`, or another layer.

**Reference graph:** USD files use references, payloads, sublayers. We store an `AssetReference` model:

```
AssetReference
 ├ source_file
 ├ target_asset
 └ layer_offset
```

Example dependency:

```
scene.usda
  ├ props.usda
  └ looks.usda
```

**Cross-file prim resolution algorithm:**

1. `resolve_prim(path)`:
   - Search local symbol table
   - Search referenced layers
   - Search sublayers
   - Search payloads
2. **Result:** `Location { file, range }` — used for go-to-definition, rename, hover.

---

### 3.8 Document State Model

Each open document keeps:

```
Document
 ├ text
 ├ syntax_tree
 ├ symbols
 └ diagnostics
```

On edit: **text change** → tree-sitter incremental parse → symbol extraction → update symbol index.

---

### 3.9 Example Navigation Query

User clicks: `</World/Looks/Wood>`.

LSP performs: `resolvePrim("/World/Looks/Wood")`.

Search order: current file → referenced files → sublayers → workspace index.

---

### 3.10 Performance Strategy (Film Assets)

Large pipelines may have thousands of USD files.

| Strategy        | Description |
|-----------------|-------------|
| **Lazy indexing** | Parse only open files and direct references. |
| **Layer cache**   | `LayerCache { parsed layers, dependency graph }`. |
| **Debounced parsing** | On edit → wait ~200 ms → parse. |

---

## 4. LSP Feature Mapping

| Feature          | Implementation                |
|------------------|-------------------------------|
| Autocomplete     | Schema registry + symbol table |
| Go-to definition | Prim path resolution          |
| Hover            | Schema metadata               |
| Rename           | AST edits                     |
| Semantic tokens  | tree-sitter tokens            |
| Formatting       | Syntax tree formatting        |
| **Diagnostics**  | Parse errors (tree-sitter); schema attribute type mismatch (OpenUSD adapter) |

### 4.1 Diagnostics

The server publishes diagnostics (squiggly lines in the editor) via LSP `textDocument/publishDiagnostics` on document open and after each change:

- **Syntax (parse) errors:** from tree-sitter (e.g. unclosed braces, invalid tokens).
- **Schema type mismatch:** when an attribute’s declared type does not match the prim’s schema (e.g. `int radius` on a `def Sphere`; schema expects `float` or `double`). Requires a build with OpenUSD; the stub adapter does not report schema diagnostics.

### 4.2 Code Highlighting

Code highlighting is provided via **semantic tokens** (LSP `textDocument/semanticTokens`) driven by the tree-sitter syntax tree and optional semantic analysis. The server can classify tokens as prims, attributes, relationships, paths, keywords, types, strings, numbers, etc., so the editor can apply theme-based colors.

**Optional: greyed-out (dimmed) code**

To reflect USD composition and variant state, the server can expose **modifiers** so the editor can render some regions with reduced opacity (greyed out):

| Condition | Behavior |
|-----------|----------|
| **Deactivated prims** | Prims with `active = false` (or under an inactive ancestor) can be reported with a *dimmed* semantic token modifier so their definitions and bodies are shown greyed out. |
| **Inactive variants** | Within a `variantSet`, the variant branch that is *not* selected (e.g. not matching the current `variantSetName` / variant selection) can be reported with the same modifier so that inactive variant blocks are greyed out. |

This gives users a clear visual distinction between:

- **Active** content (normal highlighting)
- **Inactive** content (greyed out): deactivated prims and non-selected variant branches

Implementation notes:

- Semantic token ranges for prims, variant sets, and variant blocks are already available from the symbol index and syntax tree.
- A configuration option (e.g. `usd-lsp.highlight.dimInactiveCode`) can enable or disable this behaviour; when disabled, all code uses normal highlighting.
- The client/theme must support the dimmed modifier (e.g. `semanticHighlighting.modifierOpacity` or an equivalent editor setting) for the effect to be visible.

---

## 5. Hard Problems & Strategies

### Scene Graph Resolution

Example: `</World/Looks/Wood>` — must resolve prim paths across files and references.

### Asset Resolution

Example: `@props/table.usd@` — requires `ArResolver`.

### Variants

Example: `variantSet "LOD"` — variant navigation adds complexity.

---

## 6. Implementation Plan

### 6.1 Final Minimal Architecture

**Target ecosystem:** OpenUSD runtime, VS Code client, tree-sitter syntax layer.

```
LSP server
  │
  ├ tree-sitter USDA parser
  │
  ├ symbol extractor
  │
  ├ workspace symbol index
  │
  └ OpenUSD adapter (USD access boundary)
        ├ schemas
        ├ shader discovery
        └ asset resolver
```

### 6.2 Suggested Implementation Order

1. **Phase 1 — Syntax:** tree-sitter USDA grammar, incremental parse, tokens, basic diagnostics.
2. **Phase 2 — Symbol index:** Prim / property / relationship extraction, single-file go-to-definition and hover.
3. **Phase 3 — OpenUSD adapter:** OpenUSD integration via an **adapter API** only. Schemas, shader discovery, asset resolver; autocomplete and richer hover. **No other source files may include OpenUSD/USD headers** — all USD access goes through the adapter.
4. **Phase 4 — Rename, formatting, semantic tokens:** Rename symbol, code formatting, semantic tokens (including optional greyed-out highlighting for deactivated prims and inactive variants), performance tuning.
5. **Phase 5 — Cross-file:** Reference graph, layer cache, `resolve_prim` across layers (uses adapter for asset resolution and optional layer loading).

### 6.3 Preparation for Phase 3 (OpenUSD adapter)

You can prepare in advance without touching OpenUSD:

- **Define the adapter API** — Decide the minimal interface the rest of the server will call. Use only standard and project types (no USD types in the API). Likely operations: resolve asset path (`@path@` → resolved path or URI), schema/type documentation for hover, attribute metadata for a type (for autocomplete/rich hover), optional shader-node listing. Document this in a short API list or header so the real adapter can be implemented to that contract.
- **Add a stub adapter** — Implement a no-op or stub that satisfies the same interface (e.g. `resolveAssetPath` returns `std::nullopt`, `getSchemaDocs` returns `std::nullopt`). Keep it in its own source file(s); no USD includes anywhere. The core (e.g. navigation, LSP) can call the adapter from day one; behavior stays unchanged until the real implementation is wired in.
- **CMake and build** — Add an option (e.g. `USE_OPENUSD` or `find_package(USD)`) so the project builds with the stub when OpenUSD is not present, and links the real adapter when it is. Document how to obtain and point to OpenUSD (version, build-from-source or install path).
- **Call sites** — Identify where the adapter will be used: hover (append schema/attribute docs from adapter), future autocomplete, Phase 5 cross-file (asset resolution). Add comments or extension points there so Phase 3 work is a drop-in.

> Rule: **no file outside the adapter module may `#include` any USD/OpenUSD header.** The adapter is the only boundary that talks to OpenUSD.

---

## 7. Tree-Sitter Grammar

A minimal grammar should support: **prims**, **attributes**, **relationships**, **variants**, **metadata**, **references**, **payloads**.

### 7.1 Grammar Skeleton (Conceptual)

Below is a simplified tree-sitter grammar structure. Section headers indicate the intent of each rule group.

**Prim definitions**

- `prim`: specifier?, type_name?, string, metadata_block?, prim_body
- `specifier`: `def` | `over` | `class`
- `type_name`: identifier

**Prim body**

- `prim_body`: `{` _prim_statement* `}`

**Prim statements**

- `_prim_statement`: attribute | relationship | metadata_assignment | variant_set | prim

**Attributes** (e.g. `float intensity = 10`)

- `attribute`: type_name, identifier, default_value?
- `default_value`: `=`, value

**Relationships** (e.g. `rel material:binding = </Looks/Wood>`)

- `relationship`: `rel`, identifier, relationship_targets?
- `relationship_targets`: `=`, path

**Paths** (e.g. `</World/Light>`)

- `path`: `<`, prim_path, `>`
- `prim_path`: `/` + segment list

**Metadata** (e.g. `kind = "component"`)

- `metadata_assignment`: identifier, `=`, value

**References / payloads** (e.g. `references = @table.usd@`, `payload = @asset.usd@`)

- `reference`: `references`, `=`, asset_path
- `payload`: `payload`, `=`, asset_path
- `asset_path`: `@` path `@`

**Variant sets** (e.g. `variantSet "LOD"`)

- `variant_set`: `variantSet`, string, `{`, variant*, `}`
- `variant`: `variant`, string, prim_body

**Values**

- `value`: number | string | path | array
- `number`, `string`, `array`, `identifier`: as usual

### 7.2 Full Grammar (JavaScript / tree-sitter)

```javascript
module.exports = grammar({
  name: "usd",

  extras: $ => [
    /\s/,
    $.comment
  ],

  rules: {
    source_file: $ =>
      repeat($._statement),

    _statement: $ =>
      choice($.prim, $.reference, $.payload),

    comment: $ =>
      token(choice(
        seq("//", /.*/),
        seq("#", /.*/)
      )),

    prim: $ =>
      seq(
        optional($.specifier),
        optional($.type_name),
        $.string,
        optional($.metadata_block),
        $.prim_body
      ),

    specifier: $ =>
      choice("def", "over", "class"),

    type_name: $ =>
      $.identifier,

    prim_body: $ =>
      seq(
        "{",
        repeat($._prim_statement),
        "}"
      ),

    _prim_statement: $ =>
      choice(
        $.attribute,
        $.relationship,
        $.metadata_assignment,
        $.variant_set,
        $.prim
      ),

    attribute: $ =>
      seq(
        $.type_name,
        $.identifier,
        optional($.default_value)
      ),

    default_value: $ =>
      seq(
        "=",
        $.value
      ),

    relationship: $ =>
      seq(
        "rel",
        $.identifier,
        optional($.relationship_targets)
      ),

    relationship_targets: $ =>
      seq(
        "=",
        $.path
      ),

    path: $ =>
      seq(
        "<",
        $.prim_path,
        ">"
      ),

    prim_path: $ =>
      /\/[A-Za-z0-9_\/]+/,

    metadata_assignment: $ =>
      seq(
        $.identifier,
        "=",
        $.value
      ),

    reference: $ =>
      seq(
        "references",
        "=",
        $.asset_path
      ),

    payload: $ =>
      seq(
        "payload",
        "=",
        $.asset_path
      ),

    asset_path: $ =>
      seq("@", /[^@]+/, "@"),

    variant_set: $ =>
      seq(
        "variantSet",
        $.string,
        "{",
        repeat($.variant),
        "}"
      ),

    variant: $ =>
      seq(
        "variant",
        $.string,
        $.prim_body
      ),

    value: $ =>
      choice(
        $.number,
        $.string,
        $.path,
        $.array
      ),

    number: $ =>
      /\d+(\.\d+)?/,

    string: $ =>
      /"[^"]*"/,

    array: $ =>
      seq(
        "[",
        optional(seq($.value, repeat(seq(",", $.value)))),
        "]"
      ),

    identifier: $ =>
      /[A-Za-z_][A-Za-z0-9_]*/,
  }
});
```

---

## 8. Future Features

- Scene graph IntelliSense
- Variant explorer
- Reference graph visualization
- Shader network validation
- Asset dependency graph
- Stage composition preview

---

## 9. License

This project is licensed under the **GNU General Public License v3.0** (GPL-3.0). See [LICENSE](LICENSE) for the full text.

It uses the [tree-sitter-usd](https://github.com/ColinKennedy/tree-sitter-usd) parser (Copyright (C) 2023 Colin Kennedy), which is also licensed under GPL-3.0.
