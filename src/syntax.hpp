#pragma once

#include "symbol.hpp"
#include "text_utils.hpp"
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

/** A single token for semantic tokens / highlighting (range + LSP-like type string). */
struct UsdToken
{
    TextRange range;
    std::string type;
};

/** A single parse diagnostic (range + message + severity for LSP mapping). */
struct UsdDiagnostic
{
    TextRange range;
    std::string message;
    int severity = 0; /* 0 = unknown, 1 = error, 2 = warning, etc. */
};

/** Smallest node at a byte offset (type + range). Empty type if none. */
struct NodeAtOffset
{
    std::string nodeType;
    TextRange range;
    bool valid() const
    {
        return !nodeType.empty();
    }
};

/**
 * Result of parsing USDA text with tree-sitter-usd.
 * Holds the syntax tree internally; query root and children without exposing C API.
 */
class UsdParseResult
{
public:
    UsdParseResult();
    ~UsdParseResult();
    UsdParseResult(UsdParseResult&& other) noexcept;
    UsdParseResult& operator=(UsdParseResult&& other) noexcept;
    UsdParseResult(const UsdParseResult&) = delete;
    UsdParseResult& operator=(const UsdParseResult&) = delete;

    /** True if a tree was produced (even if it contains ERROR nodes). */
    bool valid() const;

    /** Root node type (e.g. "module") or empty if not valid. */
    std::string rootType() const;

    /** Number of direct children of the root. */
    std::size_t rootChildCount() const;

    /** Type name of the root's child at index, or empty if out of range. */
    std::string rootChildType(std::size_t index) const;

    /** True if the root or any descendant is an ERROR node. */
    bool hasErrorNode() const;

    /** Returns true if any direct child of root has the given type. */
    bool rootHasChildOfType(const std::string& typeName) const;

    /** Returns true if any descendant of root (including root) has the given type. */
    bool hasRootDescendantOfType(const std::string& typeName) const;

private:
    struct Impl;
    Impl* m_impl = nullptr;

    friend UsdParseResult parseUsda(const std::string& text);
    friend void incrementalParseUsda(UsdParseResult* result,
                                     void* parser,
                                     const std::string& newText,
                                     const std::vector<AppliedEdit>& edits);
    friend std::vector<UsdToken> getTokens(const UsdParseResult& result);
    friend std::vector<UsdDiagnostic> getDiagnostics(const UsdParseResult& result,
                                                     const std::string& text);
    friend DocumentSymbols extractSymbols(const UsdParseResult& result,
                                          const std::string& text,
                                          const std::string& filePath);
    friend struct NodeAtOffset;
    friend NodeAtOffset getNodeAtOffset(const UsdParseResult& result,
                                        const std::string& text,
                                        std::size_t byteOffset);
    friend std::vector<std::pair<TextRange, std::string>>
    getAssetPathNodes(const UsdParseResult& result, const std::string& text);
    friend std::vector<std::vector<std::pair<TextRange, std::string>>>
    getColorArrayElements(const UsdParseResult& result, const std::string& text);
};

/** Parse USDA source text; returns a result holding the syntax tree (or invalid on failure). */
UsdParseResult parseUsda(const std::string& text);

/** Create a parser for incremental USDA parsing; caller must call deleteUsdaParser when done. */
void* createUsdaParser();

/** Release a parser created by createUsdaParser. */
void deleteUsdaParser(void* parser);

/**
 * Update result with an incremental parse (newText, edits applied in order).
 * If result has no tree yet, does a full parse. Parser must be from createUsdaParser.
 */
void incrementalParseUsda(UsdParseResult* result,
                          void* parser,
                          const std::string& newText,
                          const std::vector<AppliedEdit>& edits);

/** Collect tokens (range + type) from the syntax tree for highlighting / semantic tokens. */
std::vector<UsdToken> getTokens(const UsdParseResult& result);

/** Collect parse error diagnostics from ERROR / MISSING nodes. */
std::vector<UsdDiagnostic> getDiagnostics(const UsdParseResult& result, const std::string& text);

/**
 * Extract prim, property, and relationship symbols from the parse result.
 * Tree-sitter remains encapsulated in the syntax layer.
 */
DocumentSymbols extractSymbols(const UsdParseResult& result,
                               const std::string& text,
                               const std::string& filePath);

/**
 * Return the smallest node spanning the given byte offset (type + range).
 * Invalid/empty if no tree or offset out of range.
 */
NodeAtOffset getNodeAtOffset(const UsdParseResult& result,
                             const std::string& text,
                             std::size_t byteOffset);

/**
 * Collect all asset_path nodes (range + raw path between @ and @).
 * Used for find-references.
 */
std::vector<std::pair<TextRange, std::string>> getAssetPathNodes(const UsdParseResult& result,
                                                                 const std::string& text);

/**
 * Collect tuple elements for each color3f[]/color4f[] attribute default list.
 * Outer vector: one entry per attribute, in document order; inner vector: one (range, raw value)
 * per tuple element in the list.
 */
std::vector<std::vector<std::pair<TextRange, std::string>>>
getColorArrayElements(const UsdParseResult& result, const std::string& text);
