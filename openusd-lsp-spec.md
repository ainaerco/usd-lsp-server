# OpenUSD Language Server Protocol (LSP) — Design Specification

> **Progress tracking**: `- [ ]` = not started · `- [x]` = implemented · `- [~]` = in progress

---

## 1. Overview

A C++ LSP server for `.usda` (USD ASCII) files. Core design principles:
- **Prim index is truth**: Tree-sitter prim index for the current file — always live, always valid on broken syntax
- **SdfLayer for referenced files only**: never for the document being edited
- **UsdStage is opt-in enrichment**: never blocks a response; two justified uses (composed visibility, namespace-aware rename)
- **Viewport-scoped visual features**: semantic tokens and inlay hints respect range parameters

---

## 2. Architecture

```
Editor (VS Code / Neovim / CLion / ...)
    │  JSON-RPC 2.0 over stdio
    ▼
┌─────────────────────────────────────────────┐
│              Transport Layer                │
└────────────────────┬────────────────────────┘
                     │
┌────────────────────▼────────────────────────┐
│            LSP Message Dispatcher           │
└───┬────────────┬────────────┬───────────────┘
    │            │            │
    ▼            ▼            ▼
Document     Feature      Workspace
  Store      Router        Index
    │                         │
    ▼                         ▼
┌──────────────────────┐   ┌──────────────────────────────────────────┐
│    Tree-sitter       │   │              pxr USD SDK                 │
│   .usda Grammar      │   │                                          │
│        +             │   │  SchemaRegistry     (no file I/O)        │
│   Prim Index         │   │  ComplianceChecker  (UsdUtils)           │
│  (current file)      │   │  SdfLayer           (referenced files)   │
│  Large-file aware    │   │  UsdStage           (opt-in, 2 uses)     │
└──────────────────────┘   │  ArResolver         (path resolution)    │
                           └──────────────────────────────────────────┘
```

---

## 3. Parsing Strategy

```
Layer 1 — Tree-sitter + Prim Index   <10ms incremental, current file, broken-syntax safe
Layer 2 — SchemaRegistry             no I/O, pre-warmed; completions + hover + diag
Layer 3 — UsdUtils::ComplianceChecker  rule-based validation, no stage required for basic rules
Layer 4 — SdfLayer                   referenced files only, LRU cached, lazy
Layer 5 — UsdStage                   opt-in; two justified uses: composed visibility + namespace rename
```

**Why the Prim Index replaces SdfLayer for the current file:**

| Property | SdfLayer | Prim Index (Tree-sitter) |
|---|---|---|
| Input source | Disk only | Live in-memory buffer |
| Handles broken syntax | ❌ | ✅ |
| Re-parse latency | 50–500ms | <10ms incremental |
| Unsaved edits | ❌ | ✅ |
| Large file performance | Full re-parse on change | Incremental subtree only |

---

## 4. Large File Strategy (300k+ Lines)

### 4.1 Protocol-Level Viewport Scoping

| Feature | Scope | Notes |
|---|---|---|
| `textDocument/semanticTokens/range` | **Viewport only** | VS Code uses range variant automatically; server computes only visible tokens |
| `textDocument/inlayHint` | **Viewport only** | Request always includes `range`; server ignores content outside it |
| `textDocument/foldingRange` | Whole file | Cheap from prim index; computed once, cached |
| `textDocument/documentSymbol` | Whole file | Prim tree already indexed; serialize only |
| `textDocument/publishDiagnostics` | Whole file | Prioritized delivery (see §4.2) |
| `textDocument/completion` / `hover` | Cursor point | Always cheap |

### 4.2 Incremental Prim Index Rebuild

On `textDocument/didChange`, Tree-sitter provides the changed AST nodes:
1. Identify PrimRecords whose `bodyRange` overlaps the edit
2. Rebuild only those records; serve rest from cache
3. Post diagnostic job for affected prims only

### 4.3 Diagnostic Prioritization

1. **Immediate** (<50ms): syntax diagnostics for edited prim only
2. **Near** (~200ms): semantic diagnostics for edited prim + siblings
3. **Background**: sweep remaining prims in batches of ~100; cancel and restart on new edit

### 4.4 Memory Budget (300k-line file estimate)

| Structure | Estimate |
|---|---|
| Raw text buffer | ~15 MB |
| Tree-sitter AST | ~60–120 MB |
| Prim Index | ~5–20 MB |
| SdfLayer cache (referenced files) | Configurable LRU, default 200 MB |

---

## 5. Large Array Strategy (1M+ Elements)

### 5.1 Two-Tier Grammar Handling

- **≤ threshold** (default 10k): fully parsed AST, element children walked normally
- **> threshold**: external scanner emits a single opaque `array_blob` node; no per-element AST nodes

### 5.2 Text-Scan Length Counting

```cpp
int CountArrayElements(const TextBuffer& buf, Range valueRange) {
    // Scan raw text [ ... ] counting commas at nesting depth 1
    // Handles nested tuples (1, 2, 3) correctly; O(n chars), no AST allocation
    int depth = 0, commas = 0;
    for (char c : buf.Slice(valueRange)) {
        if (c == '(' || c == '[') depth++;
        else if (c == ')' || c == ']') depth--;
        else if (c == ',' && depth == 1) commas++;
    }
    return commas + 1;
}
```

### 5.3 Array Hint Rendering

| Array size | Hint behavior |
|---|---|
| ≤ 10k | Count from AST, immediate |
| 10k – 1M | Async text-scan, shown when ready |
| > 1M | Instant estimate (newline density), exact count lazy |

Individual element values are **never** rendered as inlay hints regardless of size.

---

## 6. Binary File Support (.usdc, .usdz, .abc)

### 6.1 Native Reading via SdfLayer

`pxr::SdfLayer::FindOrOpen()` reads all registered `SdfFileFormat` types natively.
`SdfLayer::ExportToString()` converts any layer to ASCII — no subprocess needed.

| Format | Plugin | Notes |
|---|---|---|
| `.usdc` | Built-in | Always available |
| `.usdz` | Built-in | Root layer inside zip |
| `.abc` | `usdAbc` | Check at startup via `SdfFileFormat::FindAllFileFormatExtensions()` |

### 6.2 File Size Guard

```
ArResolver resolves path → file_size check
    ├─ < 50 MB    → open immediately
    ├─ 50–500 MB  → open in background + progress notification
    └─ > 500 MB   → window/showMessageRequest:
                    [Open] [Prim paths only] [Cancel]
```

"Prim paths only" opens the layer and reads prim names/paths without loading values.

### 6.3 Virtual Document Scheme

Binary go-to-definition exposes a `usd-readonly://` virtual URI:
- SdfLayer opens binary, `ExportToString` → ASCII stored in DocumentStore
- Editor opens read-only tab labelled `mesh.usdc [read-only · binary]`
- Full LSP features (hover, go-to-def, hints) work on virtual doc
- Writes rejected with a notification

### 6.4 Plugin Discovery at Startup

```cpp
auto formats = SdfFileFormat::FindAllFileFormatExtensions();
bool hasAlembic = formats.count("abc") > 0;
```

Missing plugin → `Information` diagnostic on `.abc` asset paths.

---

## 7. Prim Index — Data Model

```
PrimIndex
└── PrimRecord
    ├── path: SdfPath
    ├── specifier: def | over | class
    ├── typeName: string
    ├── nameRange: Range
    ├── bodyRange: Range
    ├── metadata
    │   ├── active: bool?
    │   ├── visibility: string?          ("inherited" | "invisible")
    │   ├── purpose: string?             ("default" | "render" | "proxy" | "guide")
    │   ├── kind: string?
    │   ├── apiSchemas: string[]
    │   └── instanceable: bool?
    ├── compositionArcs: { references, payload, inherits, specializes, variantSets }
    └── attributes: AttrRecord[]
        ├── typeName, isArray, name, namespace, variability
        ├── valueRange: Range
        ├── arrayLength: int?            (-1 = large, compute async)
        ├── timeSampleCount: int?
        └── connections: PathRecord[]
```

---

## 8. Feature Specifications

### 8.1 Diagnostics (`textDocument/publishDiagnostics`)

- [x] **Syntax** (Tree-sitter, <20ms, edited prim):
  - [x] Unmatched braces / parentheses
  - [ ] Missing prim name after specifier
  - [ ] Invalid token in value position
  - [ ] Malformed SdfPath strings

- [ ] **Semantic** (Prim Index + SchemaRegistry):
  - [ ] Unknown prim type name
  - [x] Attribute type mismatch
  - [ ] Duplicate prim path in file
  - [ ] Invalid metadata keys
  - [x] Unknown `apiSchemas` entry
  - [ ] Relationship target not in local index
  - [ ] Variant selection references undefined variant
  - [ ] Non-uniform attribute inside `instanceable` prim (will be stripped)

- [ ] **Compliance** (UsdUtils::ComplianceChecker C++ API):
  - [ ] USD compliance rules (missing required properties, invalid topology)
  - [ ] ARKit compliance rules (when targeting `.usdz` / Apple platforms)
  - [ ] Configurable rule sets via `usdLsp.compliance.ruleSet`

- [ ] **Cross-file** (Prim Index + SdfLayer + size guard):
  - [ ] Reference/payload target prim not found in target file
  - [ ] Asset path unresolvable via ArResolver
  - [ ] Circular reference chain in workspace arc graph
  - [ ] Binary reference requires missing SdfFileFormat plugin

- [ ] **Variant coverage** (Prim Index):
  - [ ] `variantSet` with no authored default selection in workspace
  - [ ] Variant defined but never selected

- [ ] **Composed** (UsdStage, opt-in):
  - [ ] Attribute silently overridden by stronger opinion in referenced layer

- [ ] **Diagnostic prioritization** (large file):
  - [ ] Immediate: edited prim only
  - [ ] Near: edited prim + siblings (~200ms)
  - [ ] Background: full sweep in batches, cancellable

---

### 8.2 Autocomplete (`textDocument/completion`)

- [x] After `def` / `over` / `class` → registered prim type names
- [ ] Inside prim body → attribute types, `rel`, `variantSet`, metadata keys
- [ ] After attribute type → namespace prefixes
- [ ] After `=` → type-appropriate literals; token attrs show allowed values
- [ ] In metadata `(` → valid keys for prim type; `apiSchemas` list
- [ ] In `apiSchemas = [...]` → registered API schema names
- [ ] In asset path `@` → workspace files; size shown for large files
- [ ] In SdfPath `</` → prim paths from workspace index
- [ ] After `references =` / `payload =` → file + prim path
- [ ] In `variantSet` → existing variant names
- [ ] Shader with info:id in sdr registry → registered input and output names
- [x] Shader, info:id attribute value → list of registered shader names from sdr registry

---

### 8.3 Go-To-Definition (`textDocument/definition`)

- [ ] Op `references` → open target (size guard), jump to `def`
- [ ] Prim path in `references` → open target (size guard), jump to `def`
- [ ] Prim path in `inherits` / `specializes`
- [ ] Prim path in `payload` → open with size guard
- [ ] Relationship target path
- [ ] Attribute connection path
- [ ] `variantSet` name
- [x] Asset path → open file; payloads, references and subLayers
- [ ] Asset path → open file; binary → virtual read-only document

---

### 8.4 Hover Documentation (`textDocument/hover`)

- [x] Prim type name → schema class name and description
- [ ] Prim type name → class inheritance chain
- [x] Attribute name → type sig, default, docstring
- [ ] Attribute name → variability
- [ ] Attribute value → parsed value, type, units
- [ ] Composition arc keyword → LIVRPS position explanation
- [ ] `apiSchemas` entry → description, contributed attributes
- [ ] SdfPath → prim type + source file
- [ ] Metadata key → description and valid values
- [ ] Value type keyword → component layout
- [ ] `instanceable = true` → prototype semantics, stripped attribute explanation
- [ ] `visibility = "invisible"` → explanation of inherited visibility model
- [ ] `purpose` value → rendering purpose model explanation
- [ ] Binary asset path → file size, format, plugin presence

---

### 8.5 Semantic Tokens & Modifiers (Visual Dimming)

- [x] **Base semantic tokens** — server sends `textDocument/semanticTokens` for prims, attributes, paths, keywords, etc. (viewport-scoped when applicable).

All dimming uses `textDocument/semanticTokens/range` (viewport-scoped).
Custom modifiers declared in `SemanticTokensLegend.tokenModifiers`.
Each category is independently toggleable and color-customizable.

#### 8.5.1 Inactive Prims (`inactive` modifier)

- [ ] **Local `active = false`** (Prim Index): apply `inactive` modifier to all tokens
  in prim's `bodyRange`
- [ ] **Inherited inactivity** *(Stage opt-in)*: parent deactivates child across layers;
  hover note → `⟨ inactive: set by /World in ./scene.usda ⟩`

#### 8.5.2 Invisible Prims (`invisible` modifier)

Visibility is a runtime rendering concept, not the same as `active`.
A prim with `visibility = "invisible"` is still composed but not rendered.

- [ ] **Local `visibility = "invisible"`** (Prim Index): apply `invisible` modifier
- [ ] **Inherited invisibility** (Prim Index, local file): walk prim ancestors in index;
  if any ancestor has `visibility = "invisible"`, apply modifier to descendants
- [ ] **Cross-layer inherited invisibility** *(Stage opt-in)*: same as inactive

**VS Code mapping suggestion**:
```json
"*.inactive":   { "foreground": "#555555" },   // fully dimmed
"*.invisible":  { "foreground": "#7a6a3a" }    // warm dim — visible but not rendering
```

#### 8.5.3 Purpose Filtering (`purposeProxy`, `purposeGuide`, `purposeRender` modifiers)

`purpose` is a `uniform token` on `UsdGeomImageable` prims. Filtering by purpose is
a common viewport operation (e.g. hide all `proxy` and `guide` prims). The LSP can
simulate this with per-purpose dimming that the user toggles per workspace.

- [ ] Detect `uniform token purpose` value from prim index
- [ ] Apply appropriate modifier to prim's `bodyRange`
- [ ] **Inherited purpose** (Prim Index, local walk): purpose does *not* inherit by
  default in USD, but a parent's purpose can imply child context; document this
- [ ] Per-purpose toggle: `usdLsp.dim.purposeProxy`, `usdLsp.dim.purposeGuide`

**VS Code mapping suggestion**:
```json
"*.purposeProxy":  { "foreground": "#4a6a7a", "fontStyle": "italic" },
"*.purposeGuide":  { "foreground": "#3a7a4a", "fontStyle": "italic" },
"*.purposeRender": { }   // no dim: render purpose is the main content
```

---

### 8.6 Inlay Hints (`textDocument/inlayHint`)

Always viewport-range scoped. All from Prim Index unless noted.
All categories independently toggled via `usdLsp.hints.*`.

#### Array & Value Hints
- [ ] **Array length** — any array attribute after `]`
  → `float[] points = [...] ⟨ 3,456 ⟩`  (large arrays async, see §5.3)
- [ ] **Time sample count** → `float xformOp:rotateX.timeSamples = { ⟨ 240 samples ⟩`
- [ ] **Allowed token values** → `uniform token purpose ⟨ "default"|"render"|"proxy"|"guide" ⟩`

#### Prim & Composition
- [ ] **Active variant selection** → `variantSet "shading" ⟨ selected: "plastic" ⟩`
- [ ] **Reference resolution** *(SdfLayer)* → `@./geo/car.usda@ ⟨ /studio/geo/car.usda ⟩`
- [ ] **Composition arc summary** → `def Xform "World" ⟨ refs:2 inh:1 ⟩`

#### PointInstancer
- [ ] **Instance count** → `def PointInstancer "Trees" ⟨ 1,243 instances ⟩`
- [ ] **Per-prototype usage** → `def Xform "Oak" ⟨ 847 instances ⟩`

#### Native Instance (instanceable)
- [ ] **Workspace reference count** → `def Xform "CarBody" ⟨ instanceable · ×24 ⟩`
- [ ] **Stripped attribute warning** → `float myAttr = 1.0 ⟨ ⚠ stripped in instances ⟩`
- [ ] **Prototype origin** *(Stage opt-in)* → `def Xform "Car_1" ⟨ → /__Prototype_3 ⟩`

---

### 8.7 Formatting (`textDocument/formatting` + `textDocument/rangeFormatting`)

Initial approach is to use SdfLayer to format the text, this may not work for partial formatting or incomplete usda files.

#### Alternative formatting approach

The formatter walks the Tree-sitter **concrete** syntax tree (CST), which includes
every whitespace token and comment — essential for a comment-preserving formatter.

#### Formatting Rules

**Indentation & Spacing**
- [ ] 4-space indent per nesting level (configurable)
- [ ] Single space around `=`
- [ ] Space after `,` in tuple literals: `(1.0, 2.0, 3.0)`
- [ ] No space between type name and `[]`: `float[]` not `float []`
- [ ] Single blank line between top-level prims; no blank line between attributes

**Array Formatting**
- [ ] Arrays below `formatInlineThreshold` (default 8 elements): single line
  → `int[] ids = [0, 1, 2, 3]`
- [ ] Arrays above threshold: one element per line with trailing comma
  → ```
    int[] ids = [
        0,
        1,
        ...
    ]```
- [ ] Large arrays (> 100 elements): never reformatted — preserve original layout

**Attribute Ordering** (when `usdLsp.format.sortAttributes = true`)
- [ ] Schema-defined attributes in declaration order first
- [ ] Namespaced attributes grouped: `xformOp:*`, `primvars:*`, `inputs:*`, `outputs:*`
- [ ] Custom (non-schema) attributes sorted alphabetically after schema attrs
- [ ] `variantSet` blocks after attributes

**Numeric Normalization** (configurable)
- [ ] Trailing zero removal: `1.0000` → `1.0`
- [ ] Scientific notation threshold: values below `1e-6` → scientific notation
- [ ] Configurable float precision per type role (position, normal, color)

**Comment Preservation**
- [ ] Inline comments stay on same line after attribute
- [ ] Block comments above prims preserved with blank line separation
- [ ] CST node preserves exact comment text; formatter re-emits verbatim

#### Format-on-Save Diagnostics
- [ ] Detect formatting violations passively and offer as code action
  `⟨ 💡 Reformat this prim ⟩` — never auto-format without user consent on large files

---

### 8.8 Rename via UsdNamespaceEditor (`textDocument/rename`)

**Two code paths depending on scope:**

**Fast path** — single-file rename, no cross-file references detected:
- [ ] Text-based rename using workspace index to find all SdfPath string occurrences
- [ ] Produces `WorkspaceEdit` with `TextEdit[]` per file
- [ ] No Stage required

**Correct path** — cross-file rename using `UsdNamespaceEditor`:
- [ ] Open UsdStage on workspace root layer (background, with size guard)
- [ ] Call `UsdNamespaceEditor::RenamePrim()` or `MovePrim()`
- [ ] Run `CanApplyEdits()` first — surface failures as a pre-rename warning:
  `⟨ ⚠ Rename blocked: prim has composition arcs that prevent editing ⟩`
- [ ] Capture resulting `SdfLayer` edits as `TextEdit[]`, apply as `WorkspaceEdit`
- [ ] Offer **relocates option**: instead of rewriting all references, author a
  `relocates` entry that silently redirects the old path. Presented as a choice:
  `[Rename + fix all references] [Rename + add relocate (preserves references)]`
- [ ] Apply edits to dependent stages via `ApplyEditsToLayerStack` if workspace has
  multiple root stages

**Constraints from the API (surfaced as pre-rename validation)**:
- [ ] Built-in properties from schemas are not renameable
- [ ] Warn when relocates are authored (they have a performance cost at composition time)
- [ ] Detect if prim is under a composition arc that blocks namespace edits

---

### 8.9 Code Actions (`textDocument/codeAction`)

**Schema & Authoring**
- [ ] Add missing required attributes (schema defaults)
- [ ] Apply API schema (insert contributed attributes)

**Composition**
- [ ] Extract prim to file + replace with `references` arc
- [ ] Inline reference (pull referenced prim into current file)
- [ ] Add variant block scaffold to existing `variantSet`
- [ ] Set default variant selection in metadata
- [ ] **Flatten layer stack** (UsdUtils::FlattenLayerStack) — collapse all sublayers
  of the current stage into a single layer; useful for delivery/export
- [ ] **Stitch clips** (UsdUtils::StitchClips) — assemble value clip layers into
  a manifest + topology file

**Formatting**
- [ ] Sort attributes by schema order
- [ ] Convert default value ↔ time samples
- [ ] Normalize float precision

**Diagnostics-triggered**
- [ ] Quick-fix unknown prim type (nearest by edit distance)
- [ ] Remove duplicate prim definition
- [ ] Fix compliance violation (where auto-fixable)

---

### 8.10 Color Provider (`textDocument/documentColor`)

- [x] Parse `(R, G, B)` / `(R, G, B, A)` from `color3f` / `color4f` attrs
- [x] Inline color swatch + native OS color picker on click
- [ ] Handle both default values and time sample keys
- [x] Write back in original format (preserve precision)
- [x] `color3f[]` arrays: swatch per element if ≤ 16; summary swatch otherwise
- [ ] Show color space annotation on hover if `colorSpace` metadata present
  (USD color management schema)

---

### 8.11 Type Hierarchy (`textDocument/typeHierarchy`)

- [ ] Supertypes: `UsdGeomMesh → Gprim → Xformable → Imageable → Typed → SchemaBase`
- [ ] Subtypes: schemas deriving from hovered type
- [ ] Applied schemas commonly used with this type

---

### 8.12 Shader Network Hints (UsdShade)

- [ ] Input driver → `inputs:roughness.connect = <...> ⟨ ← UsdPreviewSurface ⟩`
- [ ] Output consumers → `outputs:surface ⟨ → 2 consumers ⟩`
- [ ] Unconnected required input → `⟨ ⚠ no value or connection ⟩`
- [x] Shader with `info:id` hover input/output → sdr documentation
- [x] Shader prim with `info:id` -> sdr documentation including documentation for inputs and outputs
- [ ] Show connectability "interfaceOnly"

---

## 9. Phase 2 Capabilities

- [ ] `textDocument/documentSymbol` — prim tree outline with icons per prim type
- [ ] `textDocument/references` — find all prims referencing/inheriting a given prim (asset paths)
- [ ] `textDocument/foldingRange` — fold prim bodies, metadata, time sample blocks
- [ ] `textDocument/selectionRange` — smart expand: value → attribute → prim → file
- [ ] `textDocument/linkedEditingRange` — keep variantSet name in sync with selections
- [ ] `workspace/symbol` — fuzzy prim search across workspace
- [ ] `workspace/diagnostic` — background circular reference scan

---

## 10. C++ Implementation

### 10.1 Libraries

| Purpose | Library |
|---|---|
| JSON-RPC / LSP | Hand-written wrapper (~200 lines) |
| JSON | `nlohmann/json` or `rapidjson` |
| Tree-sitter | `tree-sitter` C library (submodule) |
| Tree-sitter-USD | `tree-sitter-usd` Tree sitter module (submodule) |
| Schema introspection | `pxr::UsdSchemaRegistry`, `pxr::SdfSchema` |
| Compliance validation | `pxr::UsdUtils::ComplianceChecker` |
| Referenced file reading | `pxr::SdfLayer` (LRU, lazy) |
| Binary formats | `pxr::SdfFileFormat` plugins |
| Path resolution | `pxr::ArResolver` |
| Namespace-aware rename | `pxr::UsdNamespaceEditor` (Stage required) |
| Layer flatten / clip stitch | `pxr::UsdUtils::FlattenLayerStack`, `UsdUtils::StitchClips` |
| Composition enrichment | `pxr::UsdStage` with `LoadNone` (opt-in) |
| Async | `std::thread` + lock-free task queue |
| Testing | `GoogleTest` + `.usda` fixture corpus |

### 10.2 Project Structure

```
usd-lsp/
├── CMakeLists.txt
├── src/
│   ├── main.cpp
│   ├── transport/
│   │   ├── JsonRpcTransport.h/cpp
│   │   └── MessageDispatcher.h/cpp
│   ├── protocol/
│   │   ├── LspTypes.h
│   │   └── LspMessages.h
│   ├── document/
│   │   ├── DocumentStore.h/cpp
│   │   └── TextBuffer.h/cpp
│   ├── parser/
│   │   ├── TreeSitterParser.h/cpp
│   │   ├── UsdaGrammar.h
│   │   ├── PrimIndexBuilder.h/cpp       # AST → PrimIndex; visibility/purpose aware
│   │   └── ArrayScanner.h/cpp
│   ├── index/
│   │   ├── PrimIndex.h/cpp
│   │   ├── WorkspaceIndex.h/cpp
│   │   └── SchemaCache.h/cpp
│   ├── semantic/
│   │   ├── SdfLayerCache.h/cpp
│   │   ├── VirtualDocumentStore.h/cpp   # usd-readonly:// virtual docs
│   │   ├── ComplianceValidator.h/cpp    # UsdUtils::ComplianceChecker wrapper
│   │   └── StageCache.h/cpp             # Opt-in LRU-3; used for rename + visibility
│   ├── features/
│   │   ├── Diagnostics.h/cpp
│   │   ├── Completion.h/cpp
│   │   ├── GotoDefinition.h/cpp
│   │   ├── Hover.h/cpp
│   │   ├── InlayHints.h/cpp
│   │   ├── SemanticTokens.h/cpp         # inactive + invisible + purpose modifiers
│   │   ├── Formatting.h/cpp             # CST-based pretty-printer
│   │   ├── Rename.h/cpp                 # Fast path + UsdNamespaceEditor path
│   │   ├── CodeActions.h/cpp
│   │   ├── ColorProvider.h/cpp
│   │   ├── TypeHierarchy.h/cpp
│   │   └── ShaderHints.h/cpp
│   └── util/
│       ├── Logger.h/cpp
│       ├── ThreadPool.h/cpp
│       └── FileSizeGuard.h/cpp
├── grammar/
│   └── tree-sitter-usda/
│       ├── grammar.js
│       └── src/
│           ├── parser.c                 # Generated
│           └── scanner.c                # External scanner (large array detection)
└── test/
    ├── fixtures/
    │   ├── small/
    │   ├── large/                       # Synthetic 300k-line files
    │   ├── binary/                      # .usdc/.usdz references
    │   └── compliance/                  # Files with known compliance violations
    └── *_test.cpp
```

### 10.3 Threading Model

```
Main Thread:     stdio read → dispatch → sync handlers → stdio write
                                       ↓
Worker Pool:     PrimIndex rebuild · diagnostics (prioritized) · compliance check
                 inlay hints (viewport) · formatting · workspace scan
                                       ↓
Low-Pri Thread:  SdfLayer opens · VirtualDoc generation · ComplianceChecker (full)
                 UsdNamespaceEditor (on rename) · StageCache (opt-in)
                                       ↓ lock-free queue
                 → DocumentStore update → publish diagnostics / refresh hints
```

---

## 11. Configuration Reference

```json
{
  "usdLsp.enableStageComposition": false,

  "usdLsp.largeArray.parseThreshold": 10000,
  "usdLsp.largeArray.countAsyncThreshold": 100000,

  "usdLsp.fileSize.smallThresholdMB": 50,
  "usdLsp.fileSize.largeThresholdMB": 500,
  "usdLsp.sdfLayerCache.maxSizeMB": 200,
  "usdLsp.stageCache.maxCount": 3,

  "usdLsp.compliance.ruleSet": "usd",      // "usd" | "arkit" | "none"

  "usdLsp.dim.inactive": true,
  "usdLsp.dim.invisible": true,
  "usdLsp.dim.purposeProxy": true,
  "usdLsp.dim.purposeGuide": true,
  "usdLsp.dim.purposeRender": false,

  "usdLsp.hints.arrays": true,
  "usdLsp.hints.timeSamples": true,
  "usdLsp.hints.tokenValues": true,
  "usdLsp.hints.instanceCount": true,
  "usdLsp.hints.instanceableWarnings": true,
  "usdLsp.hints.compositionArcs": true,
  "usdLsp.hints.shaderNetwork": true,

  "usdLsp.format.indentSize": 4,
  "usdLsp.format.inlineArrayThreshold": 8,
  "usdLsp.format.sortAttributes": false,
  "usdLsp.format.normalizeFloatPrecision": false,

  "usdLsp.rename.preferRelocates": false,

  "usdLsp.diagnostics.variantCoverage": true,
  "usdLsp.diagnostics.circularReferences": true
}
```

---

## 12. Known Challenges & Mitigations

| Challenge | Mitigation |
|---|---|
| 300k-line initial index build | Lazy: parse visible range first, background-sweep rest |
| Tree-sitter AST memory for huge files | External scanner collapses large array content to opaque blobs |
| 1M-element array length | Text-scan on background thread; instant estimate, exact count lazy |
| Inherited visibility local walk | Parent-walk in prim index is O(depth), bounded by max nesting |
| SdfLayer binary load time | Size guard + background load + virtual doc cache |
| `usdAbc` plugin absent | Detect at startup; `Information` diagnostic on `.abc` references |
| UsdNamespaceEditor requires Stage | Stage opened only on explicit rename trigger, not proactively |
| Relocates performance cost | Warn user; document that relocates slow composition |
| Formatter breaking large arrays | Hard cap: never reformat arrays > 100 elements |
| CST comment attachment ambiguity | Comments within a prim body attached to nearest following node |
| ComplianceChecker false positives | Configurable rule set; unknown rules default to `Information` |

---

## 13. Phased Delivery

| Phase | Deliverables | Effort | Status |
|---|---|---|---|
| **0 — Scaffold** | Transport + dispatcher + document store + logging | 1–2 wks | Done |
| **1 — Prim Index** | Tree-sitter grammar + PrimIndexBuilder (visibility/purpose aware) + large arrays | 2–3 wks | Done |
| **2 — Visual Features** | Semantic tokens (range), inactive/invisible/purpose dimming, folding | 2–3 wks | Partial (semantic tokens) |
| **3 — Diagnostics** | Schema registry, type errors, compliance checker, prioritized delivery | 2–3 wks | Partial (parse + schema type mismatch) |
| **4 — Completion** | Schema-aware completions, asset paths, SdfPath completions | 2–3 wks | — |
| **5 — Navigation** | Go-to-definition, workspace index, virtual docs for binary files | 2–3 wks | Partial (go-to-def, go-to-type-def, find refs for asset paths) |
| **6 — Hover + Hints** | Hover docs, all inlay hints (viewport-scoped, large-array aware) | 2–3 wks | Partial (hover) |
| **7 — Formatting** | CST pretty-printer, range formatting, format-on-save | 2–3 wks | — |
| **8 — Rich Actions** | Code actions, color provider, type hierarchy, shader hints | 3–4 wks | — |
| **9 — Rename** | Fast-path rename + UsdNamespaceEditor path + relocates option | 2–3 wks | — |
| **10 — Stage Enrichment** | Opt-in Stage: composed visibility/inactivity, instance proxy hints | 2–3 wks | — |
| **11 — Polish** | References, document symbols, linked editing, workspace diagnostics | 3–4 wks | — |
