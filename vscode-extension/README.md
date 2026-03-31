# USD LSP — VS Code Extension

This extension provides Language Server Protocol (LSP) support for **USDA** (OpenUSD ASCII) files in VS Code, including:

- **Semantic highlighting** — keywords, types, strings, properties, etc., driven by the LSP server
- **Go to definition** — prim paths and properties (single-file)
- **Hover** — documentation for prims and attributes (with OpenUSD schema docs when the server is built with OpenUSD)

## Prerequisites

1. **Build the LSP server** (from the repo root):

   ```bash
   cmake -B build
   cmake --build build --config Release
   ```

   On Windows with Visual Studio, the executable is at `build\src\Release\usd-lsp-server.exe`.  
   With Ninja (Linux/macOS): `build/usd-lsp-server`.

2. **Server on PATH** or set the path in settings (see below).

## Installation

- **From source (development):** Open this repo in VS Code, open the `vscode-extension` folder or the repo root, then run the extension from the Run and Debug view (F5). The launch config uses the built server from `build/` when the workspace is the repo root.
- **Packaged:** From `vscode-extension/` run `npm run compile` then `npx @vscode/vsce package`. Install the resulting `.vsix` via **Extensions: Install from VSIX**. Set **Usd-Lsp > Server: Path** to the full path of `usd-lsp-server.exe` (e.g. `E:\dev\usd-lsp-server\build\src\Release\usd-lsp-server.exe`) if the server is not on PATH.

## Configuration

| Setting | Description | Default |
|--------|--------------|--------|
| `usd-lsp.server.path` | Path to the `usd-lsp-server` executable. | `usd-lsp-server` (must be on PATH). If the workspace folder contains `build/src/Release/usd-lsp-server.exe` (Windows) or `build/usd-lsp-server` (Unix), that path is used automatically when the setting is left at default. |
| `usd-lsp.server.args` | Optional arguments passed to the server. | `[]` |

## Semantic highlighting

Semantic highlighting is provided by the LSP server via `textDocument/semanticTokens`. To see it:

1. Ensure **Editor: Semantic Highlighting** is enabled (Settings → search “semantic highlighting”, or `editor.semanticHighlighting.enabled`).
2. Open a `.usda` file. The server will send token types (keyword, type, string, variable, property, number, comment) so the editor can apply your theme’s semantic colors.

You can customize colors under **Editor: Semantic Token Color Customizations** for the `usda` language if desired.

## Debugging

- **Output:** View → Output, then choose **“USD LSP”** in the dropdown. You should see Extension activated → Server path → Starting server → Client state 1->3 → Server start promise resolved → LSP trace set to → Server ready. If the last three lines never appear, run USD LSP: Restart Server.
- **Restart server:** Command Palette (`Ctrl+Shift+P` / `Cmd+Shift+P`) → **“USD LSP: Restart Server”** to restart the language server without reloading the window.
- **LSP trace:** In Settings, set **Usd-Lsp: Trace** to **verbose**, then run **USD LSP: Restart Server**. Open or focus a `.usda` file; LSP requests (e.g. `textDocument/semanticTokens/full`) will appear in the USD LSP output.

## Building the extension

```bash
cd vscode-extension
npm install
npm run compile
```

### Packaging as .vsix

To create a distributable `.vsix` package:

1. **Install vsce** (if not already installed):
   ```bash
   npm install -g @vscode/vsce
   ```

2. **Package the extension**:
   ```bash
   vsce package
   ```

This creates `usd-lsp-<version>.vsix` in the `vscode-extension/` folder. Install it via **Extensions: Install from VSIX** in VS Code.

## License

GPL-3.0 (see repository root LICENSE).
