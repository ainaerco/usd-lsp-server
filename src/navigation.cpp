#include "navigation.hpp"
#include "adapter.hpp"
#include "document.hpp"
#include "syntax.hpp"
#include "text_utils.hpp"
#include <cctype>

static bool positionInRange(int line, int column, const TextRange& r)
{
    if(line < r.startLine || (line == r.startLine && column < r.startColumn))
        return false;
    if(line > r.endLine || (line == r.endLine && column >= r.endColumn))
        return false;
    return true;
}

static std::string normalizePrimPath(std::string s)
{
    while(!s.empty() && (s.front() == '<' || std::isspace(static_cast<unsigned char>(s.front()))))
        s.erase(0, 1);
    while(!s.empty() && (s.back() == '>' || std::isspace(static_cast<unsigned char>(s.back()))))
        s.pop_back();
    if(!s.empty() && s.front() != '/')
        s = "/" + s;
    return s;
}

static std::string nodeTextAtRange(const std::string& text, const TextRange& range)
{
    std::size_t start = positionToOffset(text, range.startLine, range.startColumn);
    std::size_t end = positionToOffset(text, range.endLine, range.endColumn);
    if(start >= text.size() || end > text.size() || start >= end)
        return {};
    return text.substr(start, end - start);
}

std::optional<Location> resolveDefinition(const Document& doc, int line, int column)
{
    const std::string& text = doc.text();
    std::size_t offset = positionToOffset(text, line, column);
    NodeAtOffset node = getNodeAtOffset(doc.getParseResult(), text, offset);
    if(!node.valid())
        return std::nullopt;
    DocumentSymbols syms = doc.getSymbols();
    if(node.nodeType == "prim_path")
    {
        std::string pathStr = nodeTextAtRange(text, node.range);
        std::string path = normalizePrimPath(pathStr);
        if(path.empty())
            return std::nullopt;
        // Phase 5: cross-file resolve_prim may use resolveAssetPath() for @path@ references.
        for(const PrimSymbol& prim : syms.prims)
        {
            if(prim.primPath() == path)
            {
                Location loc;
                loc.file = prim.file();
                loc.range = prim.range();
                return loc;
            }
        }
        return std::nullopt;
    }
    for(const PropertySymbol& prop : syms.properties)
    {
        if(positionInRange(line, column, prop.range()))
        {
            Location loc;
            loc.file = prop.file();
            loc.range = prop.range();
            return loc;
        }
    }
    for(const RelationshipSymbol& rel : syms.relationships)
    {
        if(positionInRange(line, column, rel.range()))
        {
            Location loc;
            loc.file = rel.file();
            loc.range = rel.range();
            return loc;
        }
    }
    for(const PrimSymbol& prim : syms.prims)
    {
        if(positionInRange(line, column, prim.range()))
        {
            Location loc;
            loc.file = prim.file();
            loc.range = prim.range();
            return loc;
        }
    }
    return std::nullopt;
}

std::optional<HoverInfo> getHover(const Document& doc, int line, int column)
{
    const std::string& text = doc.text();
    std::size_t offset = positionToOffset(text, line, column);
    NodeAtOffset node = getNodeAtOffset(doc.getParseResult(), text, offset);
    if(!node.valid())
        return std::nullopt;
    DocumentSymbols syms = doc.getSymbols();
    if(node.nodeType == "prim_path")
    {
        std::string pathStr = nodeTextAtRange(text, node.range);
        std::string path = normalizePrimPath(pathStr);
        for(const PrimSymbol& prim : syms.prims)
        {
            if(prim.primPath() == path)
            {
                HoverInfo h;
                h.range = node.range;
                h.contents = "Prim " + prim.primPath();
                if(!prim.specifier().empty() || !prim.typeName().empty())
                {
                    h.contents.clear();
                    if(!prim.specifier().empty())
                        h.contents += prim.specifier() + " ";
                    if(!prim.typeName().empty())
                        h.contents += prim.typeName() + " ";
                    h.contents += "\"" + prim.primPath() + "\"";
                }
                std::optional<std::string> schemaDocs = getSchemaDocs(prim.typeName());
                if(schemaDocs.has_value() && !schemaDocs->empty())
                {
                    if(!h.contents.empty())
                        h.contents += "\n\n---\n\n";
                    h.contents += *schemaDocs;
                }
                return h;
            }
        }
        HoverInfo h;
        h.range = node.range;
        h.contents = "Path " + path;
        return h;
    }
    for(const PropertySymbol& prop : syms.properties)
    {
        if(positionInRange(line, column, prop.range()))
        {
            HoverInfo h;
            h.range = node.range;
            h.contents = prop.propertyType().empty()
                             ? prop.propertyName()
                             : prop.propertyType() + " " + prop.propertyName();
            std::string primType;
            for(const PrimSymbol& prim : syms.prims)
            {
                if(prim.primPath() == prop.primPath())
                {
                    primType = prim.typeName();
                    break;
                }
            }
            if(!primType.empty())
            {
                std::optional<std::string> attrDocs =
                    getAttributeDocs(primType, prop.propertyName());
                if(attrDocs.has_value() && !attrDocs->empty())
                {
                    if(!h.contents.empty())
                        h.contents += "\n\n---\n\n";
                    h.contents += *attrDocs;
                }
            }
            return h;
        }
    }
    for(const RelationshipSymbol& rel : syms.relationships)
    {
        if(positionInRange(line, column, rel.range()))
        {
            HoverInfo h;
            h.range = node.range;
            h.contents = "rel " + rel.name();
            if(!rel.targets().empty())
            {
                h.contents += " → ";
                for(std::size_t i = 0; i < rel.targets().size(); ++i)
                {
                    if(i > 0)
                        h.contents += ", ";
                    h.contents += rel.targets()[i];
                }
            }
            return h;
        }
    }
    for(const PrimSymbol& prim : syms.prims)
    {
        if(positionInRange(line, column, prim.range()))
        {
            HoverInfo h;
            h.range = node.range;
            h.contents = "Prim " + prim.primPath();
            if(!prim.specifier().empty() || !prim.typeName().empty())
            {
                h.contents.clear();
                if(!prim.specifier().empty())
                    h.contents += prim.specifier() + " ";
                if(!prim.typeName().empty())
                    h.contents += prim.typeName() + " ";
                h.contents += "\"" + prim.primPath() + "\"";
            }
            std::optional<std::string> schemaDocs = getSchemaDocs(prim.typeName());
            if(schemaDocs.has_value() && !schemaDocs->empty())
            {
                if(!h.contents.empty())
                    h.contents += "\n\n---\n\n";
                h.contents += *schemaDocs;
            }
            return h;
        }
    }
    return std::nullopt;
}
