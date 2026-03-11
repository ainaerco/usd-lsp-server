#pragma once

#include "syntax.hpp"
#include "text_utils.hpp"
#include <string>
#include <vector>

class Document
{
public:
    Document() = default;
    Document(std::string text, std::string path);
    ~Document();
    Document(Document&& other) noexcept;
    Document& operator=(Document&& other) noexcept;
    Document(const Document&) = delete;
    Document& operator=(const Document&) = delete;

    static Document createFromPath(const std::string& path);

    const std::string& text() const;
    const std::string& path() const;

    void setText(std::string text);
    void setPath(std::string path);

    /** Apply LSP-style edits; updates text and runs incremental or full parse. */
    void applyEdits(const std::vector<TextEdit>& edits);

    /** Current parse result (lazy parse on first access). */
    const UsdParseResult& getParseResult() const;

    /** Extracted prim, property, and relationship symbols (recomputed on each call). */
    DocumentSymbols getSymbols() const;

private:
    void ensureParsed() const;

    std::string m_text;
    std::string m_path;
    mutable void* m_parser = nullptr;
    mutable UsdParseResult m_parseResult;
};
