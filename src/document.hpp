#pragma once

#include <string>

class Document
{
public:
    Document() = default;
    Document(std::string text, std::string path);

    static Document createFromPath(const std::string& path);

    const std::string& text() const;
    const std::string& path() const;

    void setText(std::string text);
    void setPath(std::string path);

private:
    std::string m_text;
    std::string m_path;
};
