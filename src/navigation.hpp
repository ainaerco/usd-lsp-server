#pragma once

#include "symbol.hpp"
#include <optional>
#include <string>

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
 * Returns nullopt if position is not on a symbol reference or definition.
 */
std::optional<Location> resolveDefinition(const Document& doc, int line, int column);

/**
 * Get hover information for the symbol at (line, column).
 * Returns nullopt if position is not on a hoverable symbol.
 */
std::optional<HoverInfo> getHover(const Document& doc, int line, int column);
