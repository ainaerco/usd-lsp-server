#pragma once

#include <string>

struct TextRange
{
    int startLine = 0;
    int startColumn = 0;
    int endLine = 0;
    int endColumn = 0;
};

class PrimSymbol
{
public:
    PrimSymbol() = default;
    PrimSymbol(std::string primPath, std::string file, TextRange range);

    const std::string& primPath() const;
    const std::string& file() const;
    const TextRange& range() const;

    void setPrimPath(std::string primPath);
    void setFile(std::string file);
    void setRange(TextRange range);

private:
    std::string m_primPath;
    std::string m_file;
    TextRange m_range;
};
