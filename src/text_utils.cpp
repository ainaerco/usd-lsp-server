#include "text_utils.hpp"
#include <algorithm>
#include <cstddef>

namespace
{
bool editLess(const TextEdit& a, const TextEdit& b)
{
    if(a.startLine != b.startLine)
        return a.startLine < b.startLine;
    return a.startColumn < b.startColumn;
}

// UTF-8: LSP line/column are in code points (characters), not bytes.

inline bool isUtf8LeadingByte(unsigned char c)
{
    return c < 0x80 || c >= 0xC0;
}

inline int utf8CodePointLength(unsigned char c)
{
    if(c < 0x80)
        return 1;
    if(c < 0xE0)
        return 2;
    if(c < 0xF0)
        return 3;
    if(c < 0xF8)
        return 4;
    return 1;
}
} // namespace

std::size_t positionToOffset(const std::string& text, int line, int column)
{
    int row = 0;
    std::size_t i = 0;
    while(row < line && i < text.size())
    {
        if(text[i] == '\n')
            ++row;
        ++i;
    }
    int col = 0;
    while(col < column && i < text.size())
    {
        unsigned char u = static_cast<unsigned char>(text[i]);
        if(isUtf8LeadingByte(u))
        {
            ++col;
            std::size_t len = static_cast<std::size_t>(utf8CodePointLength(u));
            if(len > 1 && i + len <= text.size())
                i += len;
            else
                ++i;
        }
        else
            ++i;
    }
    return i;
}

std::pair<int, int> offsetToPoint(const std::string& text, std::size_t offset)
{
    int row = 0;
    std::size_t lineStart = 0;
    for(std::size_t i = 0; i < text.size() && i < offset; ++i)
    {
        if(text[i] == '\n')
        {
            ++row;
            lineStart = i + 1;
        }
    }
    int column = 0;
    for(std::size_t i = lineStart; i < offset && i < text.size();)
    {
        unsigned char u = static_cast<unsigned char>(text[i]);
        if(isUtf8LeadingByte(u))
            ++column;
        std::size_t len = static_cast<std::size_t>(utf8CodePointLength(u));
        if(len > 1 && i + len <= text.size())
            i += len;
        else
            ++i;
    }
    return {row, column};
}

std::pair<std::string, std::vector<AppliedEdit>> applyEdits(const std::string& oldText,
                                                            const std::vector<TextEdit>& edits)
{
    if(edits.empty())
        return {oldText, {}};

    std::vector<TextEdit> sorted = edits;
    std::sort(sorted.begin(), sorted.end(), editLess);

    std::vector<AppliedEdit> applied;
    applied.reserve(sorted.size());

    std::string newText;
    newText.reserve(oldText.size());

    std::size_t pos = 0;
    for(const TextEdit& e : sorted)
    {
        std::size_t startByte = positionToOffset(oldText, e.startLine, e.startColumn);
        std::size_t endByte = positionToOffset(oldText, e.endLine, e.endColumn);
        // Current document before this edit: newText + oldText[pos:]. Byte offset of
        // startByte in current doc is newText.size() + (startByte - pos).
        std::size_t startByteCurrent = newText.size() + (startByte - pos);
        std::size_t oldEndByteCurrent = startByteCurrent + (endByte - startByte);
        std::size_t newEndByteCurrent = startByteCurrent + e.newText.size();

        std::string currentDoc = newText;
        if(pos < oldText.size())
            currentDoc.append(oldText, pos, oldText.size() - pos);
        auto [startRow, startCol] = offsetToPoint(currentDoc, startByteCurrent);
        auto [oldEndRow, oldEndCol] = offsetToPoint(currentDoc, oldEndByteCurrent);

        std::string docAfterEdit = newText;
        if(startByte > pos)
            docAfterEdit.append(oldText, pos, startByte - pos);
        docAfterEdit.append(e.newText);
        if(endByte < oldText.size())
            docAfterEdit.append(oldText, endByte, oldText.size() - endByte);
        auto [newEndRow, newEndCol] = offsetToPoint(docAfterEdit, newEndByteCurrent);

        applied.push_back({static_cast<uint32_t>(startByteCurrent),
                           static_cast<uint32_t>(oldEndByteCurrent),
                           static_cast<uint32_t>(newEndByteCurrent),
                           static_cast<uint32_t>(startRow),
                           static_cast<uint32_t>(startCol),
                           static_cast<uint32_t>(oldEndRow),
                           static_cast<uint32_t>(oldEndCol),
                           static_cast<uint32_t>(newEndRow),
                           static_cast<uint32_t>(newEndCol)});

        if(startByte > pos)
            newText.append(oldText, pos, startByte - pos);
        newText.append(e.newText);
        pos = endByte;
    }
    if(pos < oldText.size())
        newText.append(oldText, pos, oldText.size() - pos);

    return {newText, applied};
}