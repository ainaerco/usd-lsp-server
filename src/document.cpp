#include "document.hpp"

Document::Document(std::string text, std::string path)
    : m_text(std::move(text)), m_path(std::move(path))
{
}

Document Document::createFromPath(const std::string& path)
{
    return Document("", path);
}

const std::string& Document::text() const
{
    return m_text;
}

const std::string& Document::path() const
{
    return m_path;
}

void Document::setText(std::string text)
{
    m_text = std::move(text);
}

void Document::setPath(std::string path)
{
    m_path = std::move(path);
}
