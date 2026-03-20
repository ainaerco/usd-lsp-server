#pragma once

#include "symbol.hpp"
#include <optional>
#include <string>
#include <vector>

class Document;

/** LSP-style location (file path + range) for go-to-definition. */
struct Location
{
    std::string file;
    TextRange range;
};

/** Hover result: range to highlight and contents (plain or markdown). */
struct HoverInfo
{
    TextRange range;
    std::string contents;
};

/**
 * Resolve the definition location for the symbol at (line, column) in the document.
 * Single-file only: searches only within the same document's symbol index.
 * For relationship target paths: navigates to relationship declaration (not prim).
 * For attribute connection paths: navigates to attribute definition (if present) or prim (if no attribute).
 * Returns nullopt if position is not on a symbol reference or definition.
 */
std::optional<Location> resolveDefinition(const Document& doc, int line, int column);

/**
 * Resolve the type definition location for the symbol at (line, column) in the document.
 * For relationship target paths: navigates to relationship declaration (not prim).
 * For attribute connection paths: navigates to attribute definition (not prim).
 * Returns nullopt if position is not on a type-definable symbol.
 */
std::optional<Location> resolveTypeDefinition(const Document& doc, int line, int column);

/**
 * Get hover information for the symbol at (line, column).
 * Returns nullopt if position is not on a hoverable symbol.
 */
std::optional<HoverInfo> getHover(const Document& doc, int line, int column);

/**
 * Find all references to the asset at (line, column) in the current document.
 * When position is on an asset_path, returns all locations (across given documents)
 * where an asset_path resolves to the same file.
 * documents: (file path, pointer to document) for each open document.
 */
std::vector<Location>
resolveReferences(const std::vector<std::pair<std::string, const Document*>>& documents,
                  const std::string& currentDocPath,
                  int line,
                  int column);
