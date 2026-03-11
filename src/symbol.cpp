#include "symbol.hpp"

PrimSymbol::PrimSymbol(std::string primPath, std::string file, TextRange range)
    : m_primPath(std::move(primPath)), m_file(std::move(file)), m_range(range)
{
}

const std::string& PrimSymbol::primPath() const
{
    return m_primPath;
}

const std::string& PrimSymbol::file() const
{
    return m_file;
}

const TextRange& PrimSymbol::range() const
{
    return m_range;
}

void PrimSymbol::setPrimPath(std::string primPath)
{
    m_primPath = std::move(primPath);
}

void PrimSymbol::setFile(std::string file)
{
    m_file = std::move(file);
}

void PrimSymbol::setRange(TextRange range)
{
    m_range = range;
}
