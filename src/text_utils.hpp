#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

/**
 * LSP-style text edit: range (0-based line/column) + replacement text.
 */
struct TextEdit
{
    int startLine = 0;
    int startColumn = 0;
    int endLine = 0;
    int endColumn = 0;
    std::string newText;
};

/**
 * Result of applying an edit: byte offsets and (row, col) for tree-sitter TSInputEdit.
 */
struct AppliedEdit
{
    uint32_t startByte = 0;
    uint32_t oldEndByte = 0;
    uint32_t newEndByte = 0;
    uint32_t startRow = 0;
    uint32_t startColumn = 0;
    uint32_t oldEndRow = 0;
    uint32_t oldEndColumn = 0;
    uint32_t newEndRow = 0;
    uint32_t newEndColumn = 0;
};

/** Convert 0-based (line, column) to byte offset in UTF-8 text. */
std::size_t positionToOffset(const std::string& text, int line, int column);

/** Convert byte offset to 0-based (row, column) in UTF-8 text. */
std::pair<int, int> offsetToPoint(const std::string& text, std::size_t offset);

/**
 * Apply edits to oldText (edits in document order; non-overlapping).
 * Returns (newText, applied edit descriptors for incremental parse).
 */
std::pair<std::string, std::vector<AppliedEdit>> applyEdits(const std::string& oldText,
                                                            const std::vector<TextEdit>& edits);
