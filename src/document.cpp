#include "document.hpp"
#include "syntax.hpp"

Document::Document(std::string text, std::string path)
    : m_text(std::move(text)), m_path(std::move(path))
{
}

Document::~Document()
{
    if(m_parser)
    {
        deleteUsdaParser(m_parser);
        m_parser = nullptr;
    }
}

Document::Document(Document&& other) noexcept
    : m_text(std::move(other.m_text)), m_path(std::move(other.m_path)), m_parser(other.m_parser),
      m_parseResult(std::move(other.m_parseResult))
{
    other.m_parser = nullptr;
}

Document& Document::operator=(Document&& other) noexcept
{
    if(this != &other)
    {
        if(m_parser)
            deleteUsdaParser(m_parser);
        m_text = std::move(other.m_text);
        m_path = std::move(other.m_path);
        m_parser = other.m_parser;
        other.m_parser = nullptr;
        m_parseResult = std::move(other.m_parseResult);
    }
    return *this;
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
    m_parseResult = parseUsda(m_text);
}

void Document::setPath(std::string path)
{
    m_path = std::move(path);
}

void Document::applyEdits(const std::vector<TextEdit>& edits)
{
    if(edits.empty())
        return;
    bool hadTree = m_parseResult.valid();
    auto [newText, applied] = ::applyEdits(m_text, edits);
    m_text = std::move(newText);
    if(hadTree)
    {
        if(!m_parser)
            m_parser = createUsdaParser();
        if(m_parser)
            incrementalParseUsda(&m_parseResult, m_parser, m_text, applied);
        else
            m_parseResult = parseUsda(m_text);
    }
    else
        ensureParsed();
}

const UsdParseResult& Document::getParseResult() const
{
    ensureParsed();
    return m_parseResult;
}

DocumentSymbols Document::getSymbols() const
{
    return extractSymbols(getParseResult(), m_text, m_path);
}

void Document::ensureParsed() const
{
    if(!m_parseResult.valid())
        m_parseResult = parseUsda(m_text);
    if(!m_parser)
        m_parser = createUsdaParser();
}
